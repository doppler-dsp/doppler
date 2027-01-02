

# File dll\_core.h



[**FileList**](files.md) **>** [**dll**](dir_c5ff741ba8e1e68126223ee4df379547.md) **>** [**dll\_core.h**](dll__core_8h.md)

[Go to the source code of this file](dll__core_8h_source.md)

_Delay-lock loop (DLL) — non-coherent early/prompt/late code tracking._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/lockdet/lockdet_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/nco/nco_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include "doppler/dp_complex.h"`
* `#include <math.h>`
* `#include "doppler/detection/detection_core.h"`
* `#include "doppler/telemetry/telemetry_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_dll\_state\_t**](structdp__dll__state__t.md) <br>_DLL state._  |
| struct | [**dp\_dll\_tlm\_t**](structdp__dll__tlm__t.md) <br>_Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch per code epoch. Zeroed in state blobs and preserved across set\_state (the hand-written triplet treats it like the borrowed_ `code` _)._ |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**dp\_dll\_accumulate**](#function-dp_dll_accumulate) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, float \_Complex d) <br>_Per-sample early/prompt/late correlate + fixed-point code-phase advance._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_dll\_apply\_inc**](#function-dp_dll_apply_inc) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, double command) <br>_Convert a commanded increment (cycles per sample) to the NCO's word, carrying what the word cannot hold into the next call._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) float | [**dp\_dll\_chip\_sign**](#function-dp_dll_chip_sign) (uint8\_t c) <br>_0/1 chip -&gt; +1/-1 BPSK sign._  |
|  int | [**dp\_dll\_configure**](#function-dp_dll_configure) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double bn, double zeta) <br>_Recompute the loop gains for a new (bn, zeta); keep the code state._  |
|  int | [**dp\_dll\_configure\_lock**](#function-dp_dll_configure_lock) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double pfa, size\_t n\_looks, double ref\_snr\_db) <br>_Tune the always-on code-lock detector to a target (pfa, n\_looks)._  |
|  void | [**dp\_dll\_configure\_lock\_raw**](#function-dp_dll_configure_lock_raw) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double up\_thresh, double down\_thresh, size\_t n\_looks, double alpha, uint32\_t n\_up, uint32\_t n\_down) <br>_Set the lock detector's raw geometry directly._  |
|  [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* | [**dp\_dll\_create**](#function-dp_dll_create) (const uint8\_t \* code, size\_t code\_len, double sps, double init\_chip, double bn, double zeta, double spacing, size\_t segments) <br>_Create a code/timing delay-locked loop over a spreading code._  |
|  void | [**dp\_dll\_destroy**](#function-dp_dll_destroy) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Destroy a DLL instance and release all memory (incl. the code copy)._  |
|  double | [**dp\_dll\_get\_bn**](#function-dp_dll_get_bn) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Loop noise bandwidth currently in use._  |
|  double | [**dp\_dll\_get\_code\_phase**](#function-dp_dll_get_code_phase) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Current prompt code phase._  |
|  double | [**dp\_dll\_get\_code\_phase\_ahead**](#function-dp_dll_get_code_phase_ahead) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, size\_t ahead) <br>_The prompt code phase_ `ahead` _samples from now, at the code NCO's present rate._ |
|  double | [**dp\_dll\_get\_code\_rate**](#function-dp_dll_get_code_rate) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_The loop's own code rate, without the carrier rate aid._  |
|  size\_t | [**dp\_dll\_get\_code\_wraps**](#function-dp_dll_get_code_wraps) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double \* at, size\_t max\_at) <br>_Where the code started over in the samples of the last_ [_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _call: the times of its code periods._ |
|  double | [**dp\_dll\_get\_last\_error**](#function-dp_dll_get_last_error) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Last discriminator output, the loop stress._  |
|  uint64\_t | [**dp\_dll\_get\_lock\_decisions**](#function-dp_dll_get_lock_decisions) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_How many decisions the lock detector has made since it was created, reset or re-tuned: it moves when_ [_**dp\_dll\_get\_lock\_stat()**_](dll__core_8h.md#function-dp_dll_get_lock_stat) _and_[_**dp\_dll\_get\_sample\_snr()**_](dll__core_8h.md#function-dp_dll_get_sample_snr) _have a new value._ |
|  double | [**dp\_dll\_get\_lock\_interval**](#function-dp_dll_get_lock_interval) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Samples between two decisions of the code lock._  |
|  [**dp\_lockdet\_rule\_t**](structdp__lockdet__rule__t.md) | [**dp\_dll\_get\_lock\_rule**](#function-dp_dll_get_lock_rule) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_The rule the code lock decision is made by: the levels the lock statistic R is compared against and the verify counts (_ [_**dp\_dll\_configure\_lock()**_](dll__core_8h.md#function-dp_dll_configure_lock) _,_[_**dp\_dll\_set\_lock\_verify()**_](dll__core_8h.md#function-dp_dll_set_lock_verify) _)._ |
|  double | [**dp\_dll\_get\_lock\_stat**](#function-dp_dll_get_lock_stat) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Last lock test statistic R (compare against the configured eta)._  |
|  int | [**dp\_dll\_get\_locked**](#function-dp_dll_get_locked) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Current lock decision (1 = locked, 0 = not), with the configured verify-count / hysteresis rule applied (see dp\_dll\_configure\_lock)._  |
|  double | [**dp\_dll\_get\_noise\_est**](#function-dp_dll_get_noise_est) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Current CFAR noise-power estimate E\|O\|^2 (offset-tap EMA)._  |
|  double | [**dp\_dll\_get\_sample\_snr**](#function-dp_dll_get_sample_snr) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_The despread signal's C/N0 over the sample rate, from the last lock decision: times the sample rate it is C/N0, Hz._  |
|  size\_t | [**dp\_dll\_get\_segments**](#function-dp_dll_get_segments) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Partial correlations per code period._  |
|  void | [**dp\_dll\_get\_state**](#function-dp_dll_get_state) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, void \* blob) <br>_Serialize the loop state into_ `blob` _._ |
|  size\_t | [**dp\_dll\_get\_symbol\_window**](#function-dp_dll_get_symbol_window) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_The lock detector's coherent window, in partials (0 when the symbol-period aid is off). Size_ `n_looks` _from it._ |
|  double | [**dp\_dll\_get\_window\_noise**](#function-dp_dll_get_window_noise) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_The noise power of one window sum (_ [_**dp\_dll\_get\_window\_sum()**_](dll__core_8h.md#function-dp_dll_get_window_sum) _), from the offset tap's estimate._ |
|  float \_Complex | [**dp\_dll\_get\_window\_sum**](#function-dp_dll_get_window_sum) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_The prompt's coherent sum over the code-period window the last epoch's look-back picked._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) double | [**dp\_dll\_held\_command**](#function-dp_dll_held_command) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s) <br>_The increment a held loop commands: the held filter's integrator alone, through the steer's gain table, plus the rate aid._  |
|  void | [**dp\_dll\_hold\_here**](#function-dp_dll_hold_here) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Mark the point a coast returns to: this rate and this filter._  |
|  int | [**dp\_dll\_init**](#function-dp_dll_init) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, const uint8\_t \* code, size\_t code\_len, double sps, double init\_chip, double bn, double zeta, double spacing) <br>_Initialise a DLL in place (no allocation); BORROWS_ `code` _._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_dll\_lock\_accumulate**](#function-dp_dll_lock_accumulate) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, float \_Complex d) <br>_Per-sample offset (noise) tap for the always-on lock detector._  |
|  void | [**dp\_dll\_lock\_epoch**](#function-dp_dll_lock_epoch) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s) <br>_Per-epoch lock-detector housekeeping: re-draw the noise offset._  |
|  void | [**dp\_dll\_lock\_look**](#function-dp_dll_lock_look) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, double norm) <br>_Fold one look into the lock detector; clear the offset tap._  |
|  size\_t | [**dp\_dll\_lookback\_segments**](#function-dp_dll_lookback_segments) (size\_t tsamps, double max\_error\_db) <br>_Derive a principled_ `segments` _count from a max tolerable async-lookback correlation-power loss, instead of hand-picking one._ |
|  int | [**dp\_dll\_params\_ok**](#function-dp_dll_params_ok) (size\_t code\_len, double sps, double init\_chip, double bn, double zeta, double spacing, size\_t segments) <br>_The DLL's one domain predicate: the arguments_ [_**dp\_dll\_create()**_](dll__core_8h.md#function-dp_dll_create) _builds a loop from._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) float | [**dp\_dll\_replica\_word**](#function-dp_dll_replica_word) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, uint32\_t w) <br>_Sub-chip code replica at one tap's phase word._  |
|  void | [**dp\_dll\_reset**](#function-dp_dll_reset) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Re-seed the loop to its create-time code phase; keep config._  |
|  int | [**dp\_dll\_set\_bn**](#function-dp_dll_set_bn) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double val) <br>_Set the loop bandwidth, keeping zeta._  |
|  void | [**dp\_dll\_set\_coast**](#function-dp_dll_set_coast) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, int coast) <br>_Hold the loop (1) or run it (0, the default)._  |
|  void | [**dp\_dll\_set\_code\_phase**](#function-dp_dll_set_code_phase) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double chips) <br>_Set the prompt code phase, in chips: the correction a holder applies to a coasting loop._  |
|  int | [**dp\_dll\_set\_lock\_verify**](#function-dp_dll_set_lock_verify) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, uint32\_t n\_up, uint32\_t n\_down) <br>_Set the lock detector's verify counts, keeping its thresholds._  |
|  void | [**dp\_dll\_set\_rate\_aid**](#function-dp_dll_set_rate_aid) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double rate\_aid) <br>_Set the carrier-aiding code-rate deviation (ratio; 0 = off)._  |
|  int | [**dp\_dll\_set\_state**](#function-dp_dll_set_state) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, const void \* blob) <br>_Restore from_ `blob` _._ |
|  int | [**dp\_dll\_set\_steer\_telemetry**](#function-dp_dll_set_steer_telemetry) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) the per-steer telemetry set: the loop filter's outputs at each steer of the symbol-period aid._  |
|  int | [**dp\_dll\_set\_steer\_telemetry\_on**](#function-dp_dll_set_steer_telemetry_on) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_dll\_set\_steer\_telemetry()**_](dll__core_8h.md#function-dp_dll_set_steer_telemetry) _for a Dll inside another object, on that object's enable; see_[_**dp\_dll\_set\_telemetry\_on()**_](dll__core_8h.md#function-dp_dll_set_telemetry_on) _._ |
|  int | [**dp\_dll\_set\_symbol\_period**](#function-dp_dll_set_symbol_period) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double partials\_per\_symbol) <br>_Give the loop the data-symbol period, so the lock detector's looks and the code discriminator's windows are coherent over a symbol instead of a quarter-epoch partial._  |
|  int | [**dp\_dll\_set\_telemetry**](#function-dp_dll_set_telemetry) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) a telemetry context and register the code loop's probes on it. Registers nine probes, emitted once per code epoch (period) and further thinned by decim: "&lt;prefix&gt;.e" (the early-minus-late envelope discriminator — the loop stress), "&lt;prefix&gt;.rate" (the tracked code rate, chips advanced per nominal chip, ~1.0 at lock —_ [_**dp\_dll\_get\_code\_rate()**_](dll__core_8h.md#function-dp_dll_get_code_rate) _, the loop's own rate, without the carrier aid; a held loop reports its held integrator's), "&lt;prefix&gt;.lock" (the CFAR lock statistic R; compare against the configured threshold), "&lt;prefix&gt;.locked" (the verify-counted lock decision, 0/1 — the lockdet output, so a consumer sees where the declare/drop rule fired without re-deriving it from the statistic) and "&lt;prefix&gt;.nco" (what the code NCO is commanded: the complete loop-filter output, the integrator, the proportional term and the carrier aid, as chips per nominal chip, at the NCO's resolution of one phase-increment step; a held loop's held command), and the two terms the lock statistic is formed from, for its decomposition (#3134): "&lt;prefix&gt;.prompt\_amp" (the epoch's last look's prompt magnitude \|P\|, the signal term) and "&lt;prefix&gt;.offset\_pwr" (that look's offset (noise) tap power \|O\|^2, the noise reference's input, of which R's denominator E\|O\|^2 is the running mean). Both are in the units the statistic is formed in_ _the look's normalized correlation. They are ONE look's terms_ _the epoch's last look_ _not the epoch's sum: with segments &gt; 1 an epoch holds several looks, and R sums \|P\|^2 over n\_looks of them, so R = sqrt(2 sum \|P\|^2 / E\|O\|^2) is rebuilt from these only as their moments (n\_looks E\|P\|^2 over E\|O\|^2), never from one epoch's pair. The last two are the correlation beside the prompt: "&lt;prefix&gt;.early" and "&lt;prefix&gt;.late", the magnitudes of the early and the late tap over the prompt's, all three summed over the window the last ".e" was formed on, so that_`e = (early^2 - late^2) / 2` _where it is not clamped. On a clean signal at lock both read_`4 (1 + s) / (7 + s)` _at a_`spacing` _of half a chip,_`s` _the code's own correlation one chip apart: 0.57 for a code that has none, 0.54 for the CCSDS 415.1-B-1 Gold code, whose is -65 / 1023. The replica changes sign over half a chip, which rounds the correlation's peak to 7/8. The loop holds the two equal, so an echo within a chip shows as both above that, and as one against the other while the loop is held. Noise adds to both. Passing NULL detaches._ |
|  int | [**dp\_dll\_set\_telemetry\_on**](#function-dp_dll_set_telemetry_on) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_dll\_set\_telemetry()**_](dll__core_8h.md#function-dp_dll_set_telemetry) _for a Dll inside another object: its probes go on an enable that object registered._ |
|  size\_t | [**dp\_dll\_state\_bytes**](#function-dp_dll_state_bytes) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>_Serialized-state byte size._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_dll\_steer**](#function-dp_dll_steer) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, double ep, double lp, double pp) <br>_The code discriminator, its filter and the NCO steer_  _the ONE steer both correlation paths call (doppler#1280)._ |
|  size\_t | [**dp\_dll\_steps**](#function-dp_dll_steps) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, size\_t max\_out) <br>_Correlate a carrier-wiped block against the local code and steer the code NCO once per code period._  |
|  size\_t | [**dp\_dll\_steps\_max\_out**](#function-dp_dll_steps_max_out) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, size\_t x\_len) <br>_The most partials one_ [_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _call on_`x_len` _samples can emit: the capacity to size its_`out` _from._ |
|  int | [**dp\_dll\_symbol\_period\_ok**](#function-dp_dll_symbol_period_ok) (size\_t segments, double partials\_per\_symbol) <br>_Whether_ [_**dp\_dll\_set\_symbol\_period()**_](dll__core_8h.md#function-dp_dll_set_symbol_period) _takes_`partials_per_symbol` _as a period to turn the symbol aid ON._ |
|  size\_t | [**dp\_dll\_take\_error**](#function-dp_dll_take_error) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, double \* sum) <br>_Take the discriminator's running sum: the steers since the last take, their sum, both zeroed._  |
|  double | [**dp\_dll\_take\_error\_mean**](#function-dp_dll_take_error_mean) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state) <br>[_**dp\_dll\_take\_error()**_](dll__core_8h.md#function-dp_dll_take_error) _as one number: the mean of the steers taken, or NaN when none were_ _the Python face of the primitive._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) uint32\_t | [**dp\_dll\_tap\_base**](#function-dp_dll_tap_base) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s) <br>_This sample's prompt tap as a phase word: its dwell CENTER (_ [_**dp\_nco\_dwell\_center()**_](nco__core_8h.md#function-dp_nco_dwell_center) _, the zero-order-hold rule), on the replica grid's origin._ |
|  void | [**dp\_dll\_tlm\_cols**](#function-dp_dll_tlm_cols) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, int32\_t \* id, double \* v, size\_t stride, size\_t n) <br>_Name the columns_ [_**dp\_dll\_tlm\_row()**_](dll__core_8h.md#function-dp_dll_tlm_row) _left and convert them to the probes' units, in place._ |
|  void | [**dp\_dll\_tlm\_flush**](#function-dp_dll_tlm_flush) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s) <br>_Report the code period just closed: a block of one event._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_dll\_tlm\_row**](#function-dp_dll_tlm_row) (const [**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s, double \* v) <br>_The telemetry row of the code period just closed._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_dll\_update**](#function-dp_dll_update) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* s) <br>_Per-period code discriminator + loop update + NCO steer on the dumped accumulators (the coherent full-epoch path)._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DLL\_AID\_MAX\_PERIOD**](dll__core_8h.md#define-dp_dll_aid_max_period)  `1048576.0`<br>_The longest symbol period, in partials, the symbol aid takes._  |
| define  | [**DP\_DLL\_DISC\_CLAMP**](dll__core_8h.md#define-dp_dll_disc_clamp)  `1.0`<br> |
| define  | [**DP\_DLL\_EPS**](dll__core_8h.md#define-dp_dll_eps)  `1e-12`<br> |
| define  | [**DP\_DLL\_OUT\_LEVEL\_PERIODS**](dll__core_8h.md#define-dp_dll_out_level_periods)  `32u`<br> |
| define  | [**DP\_DLL\_STATE\_MAGIC**](dll__core_8h.md#define-dp_dll_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('D','L','L',' ')`<br>_State-blob magic for the DLL (FourCC "DLL ")._  |
| define  | [**DP\_DLL\_STATE\_VERSION**](dll__core_8h.md#define-dp_dll_state_version)  `/* multi line expression */`<br>_DLL blob layout version; the trailing comment is its history._  |
| define  | [**DP\_DLL\_TLM\_COLS**](dll__core_8h.md#define-dp_dll_tlm_cols)  `10`<br> |

## Detailed Description


Tracks the code phase of a continuous, repeating spreading code (e.g. a PN / Gold sequence) on a _carrier-wiped_ sample stream. Per sample it correlates the input against three taps of a 2-samples/chip interpolated local-code replica — early (`+spacing` chips), prompt, late (`-spacing` chips) — accumulating an integrate-and-dump over one code period; per period it runs the power-domain non-coherent early-minus-late discriminator `0.5 * (|E|^2 - |L|^2) / |P|^2`, filters it through an embedded 2nd-order [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md), and steers an embedded fixed-point NCO ([**dp\_nco\_state\_t**](structdp__nco__state__t.md)) that tracks the code phase — a 32-bit phase accumulator, exact integer wraparound, no open-ended floating-point drift.


It pairs with the carrier loop ([**costas\_core.h**](costas__core_8h.md)): the carrier loop wipes the carrier, the DLL wipes the code. The block API (dp\_dll\_steps) is the Python face; the JM\_FORCEINLINE [**dp\_dll\_accumulate()**](dll__core_8h.md#function-dp_dll_accumulate)/dp\_dll\_update() are the C composition API a tracking channel inlines into its own sample loop.


Lifecycle: `dp_dll_create -> (steps / configure / reset)* -> dp_dll_destroy`, or embed by value with [**dp\_dll\_init()**](dll__core_8h.md#function-dp_dll_init) (which BORROWS the caller-owned code, and always runs with `segments == 1` — there is no by-value counterpart to `dp_dll_create()`'s `segments` parameter).



```C++
uint8_t code[31] = { ... };  // 0/1 chips, one period
dp_dll_state_t *d = dp_dll_create(code, 31, 2, 0.0, 0.01, 0.707, 0.5, 1);
size_t cap = dp_dll_steps_max_out(d, rx_len);    // the call's bound
float _Complex *sym = dp_xmallocn(cap, sizeof *sym); // aborts on OOM
size_t k = dp_dll_steps(d, rx, rx_len, sym, cap); // one prompt per period
double phase = d->chip_pos;                     // tracked code phase, chips
free(sym);
dp_dll_destroy(d);
```
 


    
## Public Functions Documentation




### function dp\_dll\_accumulate 

_Per-sample early/prompt/late correlate + fixed-point code-phase advance._ 
```C++
JM_FORCEINLINE  JM_HOT int dp_dll_accumulate (
    dp_dll_state_t * s,
    float _Complex d
) 
```



Correlates the carrier-wiped sample `d` against the early, prompt and late code taps at this sample's dwell-CENTER phase ([**dp\_dll\_tap\_base**](dll__core_8h.md#function-dp_dll_tap_base), the taps `tap_spacing` either side, all wrapping over the periodic code as phase words), then advances the embedded fixed-point NCO by one sample and re-derives `chip_pos` from its POST-advance (dwell-START-of-next-sample) phase (never independently accumulated — see [**dp\_dll\_state\_t::chip\_pos**](structdp__dll__state__t.md#variable-chip_pos)). Inline, zero call overhead.




**Parameters:**


* `s` DLL state. Must be non-NULL. 
* `d` One carrier-wiped input sample. 



**Returns:**

1 if this sample's advance wrapped the code period (a period boundary), 0 otherwise. A plain return value, not a persistent struct field — a stored wrap flag that a caller forgets to consume is exactly the class of bug an earlier attempt at this redesign hit (a stale flag causing an infinite loop under segments&gt;1 stress); a local value cannot go stale. 





        

<hr>



### function dp\_dll\_apply\_inc 

_Convert a commanded increment (cycles per sample) to the NCO's word, carrying what the word cannot hold into the next call._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_dll_apply_inc (
    dp_dll_state_t * s,
    double command
) 
```



The one conversion of the loop's command: [**dp\_dll\_steer()**](dll__core_8h.md#function-dp_dll_steer) uses it for a live steer and for a held one, so a held rate and a steered rate round the same way. Call it once per period boundary, never between two: the remainder is the running difference between the commanded and the applied phase, and a word replaced before a sample is stepped would count its command twice.


The remainder lies from 0 to 2^-32, one phase-word step, inclusive, and a caller relies on that interval and on no value inside it. For a command from -2^-53 up to, not including, 0 strict IEEE evaluation rounds `f - floor(f)` up to 1.0 and leaves exactly one step; a build that reassociates under -ffast-math (clang's -O3 on a command it can fold) computes `f - (floor(f) + word)`, the exact remainder, a hair under it. What is shown: by reasoning, for a command below about 2^20 cycles per sample in magnitude (where `floor(f) + word` is exact), and by the pin in test\_dll\_core.c. What is not: the bound beyond 2^20, which no loop reaches  a command is a fraction of a cycle per sample.




**Parameters:**


* `s` DLL state. Must be non-NULL. 
* `command` The commanded increment, cycles per sample. 




        

<hr>



### function dp\_dll\_chip\_sign 

_0/1 chip -&gt; +1/-1 BPSK sign._ 
```C++
JM_FORCEINLINE float dp_dll_chip_sign (
    uint8_t c
) 
```





**Parameters:**


* `c` Chip; only its LSB is read. 



**Returns:**

+1.0f for an even `c` (chip 0), -1.0f for an odd one (chip 1). 





        

<hr>



### function dp\_dll\_configure 

_Recompute the loop gains for a new (bn, zeta); keep the code state._ 
```C++
int dp_dll_configure (
    dp_dll_state_t * state,
    double bn,
    double zeta
) 
```



Re-derives the 2nd-order loop filter's proportional and integral gains for a new noise bandwidth and damping, leaving the tracked code phase, code rate and correlator accumulators untouched — retune the loop mid-run (e.g. narrow the bandwidth once pulled in) without dropping lock.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `bn` Loop noise bandwidth, normalised to the code-period rate. 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 



**Returns:**

DP\_OK; DP\_ERR\_INVALID, changing nothing, when (bn, zeta) is outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok)  a NaN gave gains that never recover, and a negative bn with zeta &gt;= 1 a zero denominator (doppler#2103). 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(1)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)
>>> d = Dll(code=code, sps=2, bn=0.01)
>>> d.configure(bn=0.02, zeta=0.707)   # widen the bandwidth mid-run
>>> round(d.bn, 3)
0.02
```
 





        

<hr>



### function dp\_dll\_configure\_lock 

_Tune the always-on code-lock detector to a target (pfa, n\_looks)._ 
```C++
int dp_dll_configure_lock (
    dp_dll_state_t * state,
    double pfa,
    size_t n_looks,
    double ref_snr_db
) 
```



The DLL carries a lock detector that reuses acquisition's non-coherent test statistic. Every emitted look (a partial in segments mode, or the full-epoch prompt when segments == 1) is also correlated at a _random off-peak_ code phase — re-drawn each epoch and kept `noise_guard` chips clear of the prompt/early/late lobe — to give a signal-free CFAR noise sample (valid for a low-sidelobe code, e.g. Gold). The offset power feeds an EMA reference `E|O|^2`; the prompt powers of `n_looks` consecutive looks are summed into `S = sum|P_k|^2`, and the detector declares lock when


R = sqrt(2 \* S / E\|O\|^2) &gt; det\_threshold\_noncoherent(pfa, n\_looks)


which under H0 has `P(R > eta) = marcum_q(n_looks, 0, eta)`. Size `n_looks` with det\_n\_noncoh(snr, ...) for the operating C/N0.


The noise-reference EMA bandwidth is sized probabilistically via [**dp\_det\_ema\_alpha()**](detection__core_8h.md#function-dp_det_ema_alpha): the signal-free `|O|^2` samples are exponential (0 dB estimator SNR per sample — a DC level in fluctuation of equal power), and `ref_snr_db` chooses the EMA output's estimator SNR (mean^2/variance). Passing 0 derives it from `n_looks:` the reference's relative std is held to an eighth of the statistic's intrinsic H0 spread (`1/sqrt(N)`), floored at ~33 dB — which reproduces the classic `1/alpha = max(1024, 32*N)` sizing exactly, now as a consequence instead of a constant.


The detector needs an off-peak code phase to sample noise from: with a very short code (fewer than ~2\*(spacing+2)+1 chips, i.e. sf &lt;= 6 at the default spacing) no offset clears the prompt/early/late lobe, the noise tap aliases the prompt, and the statistic pins below threshold — locked stays 0 (fail-closed) no matter the signal. Use a code of &gt;= 7 chips (real spreading codes are far longer) for a meaningful lock decision.


The decision itself runs through an embedded lock detector ([**lockdet\_core.h**](lockdet__core_8h.md)) rather than a single-comparison latch: `locked` flips up only after det\_verify\_count(pfa, pfa\*1e-3) CONSECUTIVE above-threshold decisions (the false-declare budget held three decades under the per-decision `pfa` — 2 straight for the default 1e-3), and drops only after 2 straight below-threshold decisions, so a statistic grazing the threshold cannot chatter the flag. Full control of the verify counts and a split declare/drop threshold pair is C-only via [**dp\_dll\_configure\_lock\_raw()**](dll__core_8h.md#function-dp_dll_configure_lock_raw).




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `pfa` Per-decision false-alarm probability, in (0, 1). 
* `n_looks` Non-coherent integration depth N (looks); clamped &gt;= 1. 
* `ref_snr_db` Noise-reference estimator SNR in dB (&gt; 0), or 0 to derive from `n_looks` as above. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when `pfa` is outside (0, 1). 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> d = Dll(code=np.zeros(31, dtype=np.uint8), sps=2)
>>> d.configure_lock(1e-3, 20)
>>> d.locked
False
>>> d.configure_lock(1e-3, 20, ref_snr_db=20.0)   # ~50-look reference
>>> d.configure_lock(2.0, 20)
Traceback (most recent call last):
    ...
ValueError: configure_lock failed (rc=-4)
```
 





        

<hr>



### function dp\_dll\_configure\_lock\_raw 

_Set the lock detector's raw geometry directly._ 
```C++
void dp_dll_configure_lock_raw (
    dp_dll_state_t * state,
    double up_thresh,
    double down_thresh,
    size_t n_looks,
    double alpha,
    uint32_t n_up,
    uint32_t n_down
) 
```



The escape hatch under [**dp\_dll\_configure\_lock()**](dll__core_8h.md#function-dp_dll_configure_lock) for a composing C caller that derives its own threshold/EMA/hysteresis geometry — the full lockdet decision rule is exposed: a split declare/drop threshold pair (level hysteresis) and both verify counts (time hysteresis; size them with [**dp\_det\_verify\_count()**](detection__core_8h.md#function-dp_det_verify_count)). Re-tuning clears the in-flight statistic and drops the lock so the next decision uses only looks gathered under the new config.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `up_thresh` Declare threshold on the statistic R (e.g. the CFAR eta from [**dp\_det\_threshold\_noncoherent()**](detection__core_8h.md#function-dp_det_threshold_noncoherent)). 
* `down_thresh` Drop threshold on R; choose &lt;= up\_thresh for level hysteresis. 
* `n_looks` Non-coherent integration depth N (looks); clamped &gt;= 1. 
* `alpha` EMA coefficient for the noise reference, in (0, 1]. 
* `n_up` Consecutive above-threshold decisions to declare lock; clamped to &gt;= 1. 
* `n_down` Consecutive below-threshold decisions to drop it; clamped to &gt;= 1. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(1)
>>> # >= 7 chips gives a usable lock statistic
>>> code = rng.integers(0, 2, 63).astype(np.uint8)
>>> chip = np.where(code & 1, -1.0, 1.0)
>>> one = np.repeat(chip, 4)                # one period: 63 chips x 4
>>> x = np.concatenate([np.tile(one, 400), one[:126]])  # 400.5 periods
>>> x = x.astype(np.complex64)
>>> d = Dll(code, sps=4, bn=0.005)
>>> # raw geometry: declare at R>3, drop at R<2.5, 8-look,
>>> # 2-of-2 hysteresis
>>> d.configure_lock_raw(3.0, 2.5, 8, 1.0 / 1024, 2, 2)
>>> _ = d.steps(x)
>>> d.locked                       # cleared the declare threshold
True
>>> bool(d.lock_stat > 3.0)
True
```
 




        

<hr>



### function dp\_dll\_create 

_Create a code/timing delay-locked loop over a spreading code._ 
```C++
dp_dll_state_t * dp_dll_create (
    const uint8_t * code,
    size_t code_len,
    double sps,
    double init_chip,
    double bn,
    double zeta,
    double spacing,
    size_t segments
) 
```



An early/prompt/late DLL that tracks the code phase of a repeating spreading sequence (PN / Gold) on a carrier-wiped sample stream. Each code period it correlates the input against three replica taps — early (`+spacing` chips), prompt, late (`-spacing` chips) — runs the power-domain early-minus-late discriminator, filters it through a 2nd-order loop, and steers a fixed-point code-phase NCO. With `segments == 1` it emits one prompt symbol per period (a coherent full-epoch integrate-and-dump); with `segments > 1` it splits each epoch into that many partial correlations, emits them, and steers on the one-period window its look-back finds free of a data transition, summed coherently: robust to an asynchronous data-symbol clock. An always-on CFAR lock detector (see [**dp\_dll\_configure\_lock**](dll__core_8h.md#function-dp_dll_configure_lock)) reports whether the loop is tracking; carrier-aiding ([**dp\_dll\_set\_rate\_aid**](dll__core_8h.md#function-dp_dll_set_rate_aid)) lets the code NCO ride a physically-coupled Doppler the discriminator alone cannot pull in at low SNR.




**Parameters:**


* `code` Spreading code (0/1 chips), one period; copied internally. 
* `code_len` Code length (chips per period). 
* `sps` Samples per chip (default 2), finite and &gt;= 1: the partials close on the code NCO's phase, so a code period need not be a whole number of samples (11 MSa/s over 5 Mcps is 2.2). 
* `init_chip` Seed code phase, chips (default 0.0). 
* `bn` Loop noise bandwidth (default 0.01), of the closed loop given a unit-slope detector (see LoopFilter). At `segments` 1 and spacing 0.5 the delivered bandwidth is `bn` times (4 zeta^2 Kd + 1) / (4 zeta^2 + 1), whatever the code length, where Kd is the discriminator's slope per chip: 1.31 at 4 samples per chip (1.02 at 2). The slope is 0 at a spacing of one chip or more. TRACKING: the perfect integrator holds the code rate, so a constant code-rate offset is followed with zero steady-state error; the offset tracked is not bounded by `bn` or the natural frequency wn = 8 zeta bn / (4 zeta^2 + 1). ACQUISITION: what is bounded is the transient of an unseeded loop handed a rate step. The phase error peaks near (rate step) / wn before the integrator has wound, and the discriminator is not periodic (a carrier loop's is), so once the peak leaves the correlation triangle there is no slip to recover through. An offset `delta` is a ramp of `delta * sf` chips per period; measured at bn 0.005 (wn 0.0094, so a ramp of 7e-5 at 127 chips and 9e-6 at 1023 is 1 wn) the unseeded step is held to twice wn, erratic from 2.2 to 2.6 times it and lost from 2.8 (examples/dll\_demo.py, dsss/tests/test\_despreader.py). Past that, seed the rate (the rate aid, [**dp\_dll\_set\_rate\_aid()**](dll__core_8h.md#function-dp_dll_set_rate_aid)) or widen `bn` for acquisition. 
* `zeta` Damping factor (default 0.707). 
* `spacing` Early/late tap offset, chips (default 0.5). 
* `segments` Partial correlations per code epoch (default 1). 1 = a coherent full-epoch integrate-and-dump (one prompt/period). &gt;1 splits each epoch into that many sub-epoch partials: it emits that many partial prompts/period and steers on the transition-free one-period window its look-back finds among them (robust to an asynchronous data-symbol clock). segments/epoch ~ samples/symbol at a downstream SymbolSync when the symbol rate is near the code rate, so choose &gt;= 2 for symbol-timing recovery. 



**Returns:**

Heap-allocated state, or NULL on allocation failure or an argument outside [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok): an empty code, `sps` under 1 or not finite, `segments` 0, a non-finite `init_chip`, `bn` and `zeta` outside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok), or a `spacing` outside (0, `code_len`/2) (doppler#2103). 




**Note:**

Caller must call [**dp\_dll\_destroy()**](dll__core_8h.md#function-dp_dll_destroy) when done. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(1)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)  # a 31-chip PN code
>>> chip = np.where(code & 1, -1.0, 1.0)    # BPSK spreading code
>>> one = np.repeat(chip, 2)                # one period: 31 chips x 2
>>> x = np.concatenate([np.tile(one, 60), one[:31]])  # 60.5 periods
>>> d = Dll(code=code, sps=2)               # 2 samples/chip loop
>>> sym = d.steps(x.astype(np.complex64))   # one prompt per period
>>> len(sym)                                # the half period ends mid-period
60
>>> round(float(np.mean(sym.real[-10:])), 1)  # despread to a clean +1
1.0
>>> round(d.code_rate, 3)                   # code NCO at nominal rate
1.0
```
 





        

<hr>



### function dp\_dll\_destroy 

_Destroy a DLL instance and release all memory (incl. the code copy)._ 
```C++
void dp_dll_destroy (
    dp_dll_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_dll\_get\_bn 

_Loop noise bandwidth currently in use._ 
```C++
double dp_dll_get_bn (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

bn, normalized to the code-period rate: the create() value or the last one [**dp\_dll\_configure()**](dll__core_8h.md#function-dp_dll_configure) / [**dp\_dll\_set\_bn()**](dll__core_8h.md#function-dp_dll_set_bn) accepted. 





        

<hr>



### function dp\_dll\_get\_code\_phase 

_Current prompt code phase._ 
```C++
double dp_dll_get_code_phase (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Phase in chips, from 0 up to code\_len (exclusive) once a sample has run (it is derived from the code NCO on every sample); exactly init\_chip, unfolded, after create/reset. 





        

<hr>



### function dp\_dll\_get\_code\_phase\_ahead 

_The prompt code phase_ `ahead` _samples from now, at the code NCO's present rate._
```C++
double dp_dll_get_code_phase_ahead (
    const dp_dll_state_t * state,
    size_t ahead
) 
```



[**dp\_dll\_get\_code\_phase()**](dll__core_8h.md#function-dp_dll_get_code_phase) is the code NCO's post-advance phase: the phase of the next sample. This adds `ahead` increments in the NCO's own 32-bit arithmetic, so it is exact until the loop next steers the NCO; a discriminator update inside those samples moves the rate by the loop's correction, which this does not see.




**Parameters:**


* `state` Must be non-NULL. 
* `ahead` Samples past the next one (0 = get\_code\_phase()). 



**Returns:**

Phase in chips, from 0 up to code\_len (exclusive). 





        

<hr>



### function dp\_dll\_get\_code\_rate 

_The loop's own code rate, without the carrier rate aid._ 
```C++
double dp_dll_get_code_rate (
    const dp_dll_state_t * state
) 
```



1 + the loop-filter output (the integrator alone at segments == 1); the code runs at this plus the rate aid. Read before the NCO truncates its command to a whole phase step, so a settled reading can sit up to one step above the rate the loop carries. A held loop reports its held integrator's rate.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Chips advanced per nominal chip (~1.0); 1.0 after create/reset. 





        

<hr>



### function dp\_dll\_get\_code\_wraps 

_Where the code started over in the samples of the last_ [_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _call: the times of its code periods._
```C++
size_t dp_dll_get_code_wraps (
    const dp_dll_state_t * state,
    double * at,
    size_t max_at
) 
```



Each code period's outputs come at the end of the call that finished it, and this says which input sample that was: `at[i]` is the time, in samples from the call's first and with its fraction, at which the replica wrapped from its last chip to its first. In between it is a straight line from the phase at the call's start to the phase at its end, so a loop that steers within the call is off by what the steer moved.


A wrap ends a period except after a [**dp\_dll\_set\_code\_phase()**](dll__core_8h.md#function-dp_dll_set_code_phase) that crossed one, which drops or adds a period's end; compare the count with the outputs the call returned, `segments` a period, to know.




**Parameters:**


* `state` Must be non-NULL. 
* `at` The times, oldest first; room for `max_at`. 
* `max_at` The most to write. 



**Returns:**

How many were written; 0 before the first call, and after a reset or [**dp\_dll\_set\_state()**](dll__core_8h.md#function-dp_dll_set_state). 





        

<hr>



### function dp\_dll\_get\_last\_error 

_Last discriminator output, the loop stress._ 
```C++
double dp_dll_get_last_error (
    const dp_dll_state_t * state
) 
```



`0.5 * (|E|^2 - |L|^2) / (|P|^2 + DP_DLL_EPS)`, clamped to +-DP\_DLL\_DISC\_CLAMP. Updated on every steer, including while coasting.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Dimensionless error from -1 to 1; 0 after create/reset. 





        

<hr>



### function dp\_dll\_get\_lock\_decisions 

_How many decisions the lock detector has made since it was created, reset or re-tuned: it moves when_ [_**dp\_dll\_get\_lock\_stat()**_](dll__core_8h.md#function-dp_dll_get_lock_stat) _and_[_**dp\_dll\_get\_sample\_snr()**_](dll__core_8h.md#function-dp_dll_get_sample_snr) _have a new value._
```C++
uint64_t dp_dll_get_lock_decisions (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The count of decisions. 





        

<hr>



### function dp\_dll\_get\_lock\_interval 

_Samples between two decisions of the code lock._ 
```C++
double dp_dll_get_lock_interval (
    const dp_dll_state_t * state
) 
```



What [**dp\_lockdet\_set\_rates()**](lockdet__core_8h.md#function-dp_lockdet_set_rates) asks for as `interval`, to size the verify counts in time. A decision takes `n_looks` looks. A look comes once a code period; with `segments > 1`, once a partial; and with [**dp\_dll\_set\_symbol\_period()**](dll__core_8h.md#function-dp_dll_set_symbol_period), once a data symbol, although its correlation window (`symbol_window`) is shorter than that.


With the symbol period on this is the nominal spacing. The loop finds the symbol boundary itself, and in noise its choice moves about while the data repeats a bit, or when there is no signal. That skips a look now and then: 1 to 2 in a hundred, so decisions come that much further apart. 

**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The samples, at the code's nominal rate. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> d = Dll((np.arange(63) * 7 % 2).astype(np.uint8), sps=2, segments=4)
>>> d.configure_lock(1e-3, 10)
>>> d.lock_interval                # ten partials of 31.5 samples
315.0
>>> d.set_symbol_period(7.24)
>>> round(d.lock_interval, 1)      # ten symbols
2280.6
```
 





        

<hr>



### function dp\_dll\_get\_lock\_rule 

_The rule the code lock decision is made by: the levels the lock statistic R is compared against and the verify counts (_ [_**dp\_dll\_configure\_lock()**_](dll__core_8h.md#function-dp_dll_configure_lock) _,_[_**dp\_dll\_set\_lock\_verify()**_](dll__core_8h.md#function-dp_dll_set_lock_verify) _)._
```C++
dp_lockdet_rule_t dp_dll_get_lock_rule (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The rule ([**dp\_lockdet\_rule()**](lockdet__core_8h.md#function-dp_lockdet_rule)). 





        

<hr>



### function dp\_dll\_get\_lock\_stat 

_Last lock test statistic R (compare against the configured eta)._ 
```C++
double dp_dll_get_lock_stat (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

R = sqrt(2 sum\|P\|^2 / E\|O\|^2) from the last completed group of n\_looks looks (dimensionless); 0 until the first group. 





        

<hr>



### function dp\_dll\_get\_locked 

_Current lock decision (1 = locked, 0 = not), with the configured verify-count / hysteresis rule applied (see dp\_dll\_configure\_lock)._ 
```C++
int dp_dll_get_locked (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

1 when locked, 0 otherwise (0 after create/reset). 





        

<hr>



### function dp\_dll\_get\_noise\_est 

_Current CFAR noise-power estimate E\|O\|^2 (offset-tap EMA)._ 
```C++
double dp_dll_get_noise_est (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Noise power on the correlator's own scale (\|partial\|^2); 0 after create/reset and after a lock re-tune. 





        

<hr>



### function dp\_dll\_get\_sample\_snr 

_The despread signal's C/N0 over the sample rate, from the last lock decision: times the sample rate it is C/N0, Hz._ 
```C++
double dp_dll_get_sample_snr (
    const dp_dll_state_t * state
) 
```



The statistic compares the prompt's power with the offset tap's, noise alone: on noise `E[R^2] = 2 n_looks`, so `R^2 / (2 n_looks) - 1` is a look's SNR, and over the samples a look sums it is one sample's. That subtracts the noise in the prompt. A value's standard deviation is about `sqrt ((1 + 2 r) / n_looks) / m`, `r` a look's SNR and `m` its samples, and with no signal one value can come out below 0.


The replica changes sign over half a chip, so the prompt has 49/64 of a rectangular chip's power and the noise tap 5/6 of the noise's: 147/160 of the SNR, 0.37 dB, which is put back. That is the mean over the chip, so it is right at a rate where the samples fall all over it; at a whole number of samples a chip it can be off by those 0.37 dB.


What it leaves is the signal as the despreader finds it: a code or carrier error, or a data transition inside a look, takes from the prompt and reads as a lower C/N0. The code's own sidelobes are in the offset tap, so a look's SNR does not read above about the chips it sums. With the symbol-period aid on, the look is the window with the most power of all it tried, which on noise alone reads above 0: by less than 0.2 of a look's noise.


It holds for the modes [**dp\_dll\_get\_window\_noise()**](dll__core_8h.md#function-dp_dll_get_window_noise) does.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Signal power over noise power in one sample; 0 before the first decision. 





        

<hr>



### function dp\_dll\_get\_segments 

_Partial correlations per code period._ 
```C++
size_t dp_dll_get_segments (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

segments, fixed at create (1 = full-period correlation). 





        

<hr>



### function dp\_dll\_get\_state 

_Serialize the loop state into_ `blob` _._
```C++
void dp_dll_get_state (
    const dp_dll_state_t * state,
    void * blob
) 
```



The borrowed code, the buffer pointers and the telemetry attachment are zeroed in the snapshot; the buffers' contents are packed field-wise.




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Caller-owned buffer of at least [**dp\_dll\_state\_bytes()**](dll__core_8h.md#function-dp_dll_state_bytes) bytes. 




        

<hr>



### function dp\_dll\_get\_symbol\_window 

_The lock detector's coherent window, in partials (0 when the symbol-period aid is off). Size_ `n_looks` _from it._
```C++
size_t dp_dll_get_symbol_window (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Window length L in partials, or 0 with the aid off. 





        

<hr>



### function dp\_dll\_get\_window\_noise 

_The noise power of one window sum (_ [_**dp\_dll\_get\_window\_sum()**_](dll__core_8h.md#function-dp_dll_get_window_sum) _), from the offset tap's estimate._
```C++
double dp_dll_get_window_noise (
    const dp_dll_state_t * state
) 
```



[**dp\_dll\_get\_noise\_est()**](dll__core_8h.md#function-dp_dll_get_noise_est) is on a look's scale: a look is one partial normalized by its nominal samples (`seg_norm = sf * sps / segments`), or with the symbol-period aid on, the sum of `aid_len` such partials. For noise white at the sample rate a partial's offset power is `s2 / seg_norm` (`s2` a sample's), so the estimate is `L s2 / seg_norm`, `L` the partials a look sums (`aid_len` under the aid, else 1). The window sum is unnormalized over `sf * sps` samples, so its noise power is `sf sps s2`, which is the estimate times `sf * sps * seg_norm / L`. That is what this returns: a composer that divides by the signal's power on the window sum's scale (carrier\_nda's unit denominator) subtracts it there.


The offset code's cross-correlation with the signal adds at most its Gold sidelobe's power, (65/1023)^2 of the signal's for Gold-1023.


**The modes it holds for**, each pinned on noise against the truth (test\_dll\_core.c, window noise): one segment (a look an epoch, `L` 1); several segments with the symbol-period aid off (a look a partial, `L` 1); several with the aid on (a look sums `aid_len` partials, `L` aid\_len). It reads the fields of the mode in force, so a call after [**dp\_dll\_set\_symbol\_period()**](dll__core_8h.md#function-dp_dll_set_symbol_period) reads the new `L` against an EMA formed under the old one until the estimate refreshes (about `1 / alpha` looks). It reads the code loop's nominal partial length, so it holds for a loop at its nominal rate: a code loop free-running on noise drifts, and a partial then holds other than `seg_norm` samples.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The noise power on the window sum's scale; 0 when the estimate is (after create, reset or a lock re-tune). 





        

<hr>



### function dp\_dll\_get\_window\_sum 

_The prompt's coherent sum over the code-period window the last epoch's look-back picked._ 
```C++
float _Complex dp_dll_get_window_sum (
    const dp_dll_state_t * state
) 
```



Each epoch the look-back (find\_max\_power) compares the natural window, the whole period, with every window that borrows the previous period's tail, and keeps the strongest: the one a data transition does not split. This is that window's complex prompt sum, unnormalized: the raw accumulator over the window's samples, not divided by their count. With one segment the whole period is the only window, so it is that epoch's own prompt sum, the emitted prompt times `sf * sps` (the emitted value is this divided by `(float)(sf * sps)`). It is computed every epoch whether or not the symbol-period aid steers the loop (the aid only changes what steers; the winner also sets the output's level). A consumer reads it after the steps() call that crossed the epoch; it is scratch, not state, and 0 after create, reset and set\_state. 

**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The winning window's prompt sum. 





        

<hr>



### function dp\_dll\_held\_command 

_The increment a held loop commands: the held filter's integrator alone, through the steer's gain table, plus the rate aid._ 
```C++
JM_FORCEINLINE  JM_HOT double dp_dll_held_command (
    const dp_dll_state_t * s
) 
```



A steer's full output also carries the proportional term, a phase correction meant for one interval; held as a rate it walks the phase off at chips per second (measured: +14 chips/s from one such steer), so the hold keeps the integrator, the loop's frequency memory.




**Parameters:**


* `s` DLL state. Must be non-NULL. 



**Returns:**

The held increment, cycles per sample. 





        

<hr>



### function dp\_dll\_hold\_here 

_Mark the point a coast returns to: this rate and this filter._ 
```C++
void dp_dll_hold_here (
    dp_dll_state_t * state
) 
```



Call while the loop is known to be on its signal; dp\_dll\_set\_coast(1) restores the filter and the integrator's rate from here.




**Parameters:**


* `state` The loop. 




        

<hr>



### function dp\_dll\_init 

_Initialise a DLL in place (no allocation); BORROWS_ `code` _._
```C++
int dp_dll_init (
    dp_dll_state_t * s,
    const uint8_t * code,
    size_t code_len,
    double sps,
    double init_chip,
    double bn,
    double zeta,
    double spacing
) 
```



The by-value counterpart to [**dp\_dll\_create()**](dll__core_8h.md#function-dp_dll_create): a tracking channel that embeds a [**dp\_dll\_state\_t**](structdp__dll__state__t.md) initialises it here and retains ownership of `code` (it is not copied or freed). `code` must hold `code_len` chips for the loop's lifetime.


Guarded like [**dp\_dll\_create()**](dll__core_8h.md#function-dp_dll_create), on one segment: an argument outside [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok) is refused and `s` is left untouched (outside it the loop's gains go NaN or its taps read past the code, doppler#2103).




**Parameters:**


* `s` State to initialise. Must be non-NULL. 
* `code` Spreading code (0/1 chips), one period; borrowed. 
* `code_len` Code length (chips per period); with the floats, inside [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok). 
* `sps` Samples per chip, finite and &gt;= 1: the partials close on the code NCO's phase, so a code period need not be a whole number of samples. 
* `init_chip` Seed code phase, chips. 
* `bn` Loop noise bandwidth, normalised to the code-period rate. 
* `zeta` Damping factor (1.0 = critical; 0.707 usual). 
* `spacing` Early/late tap offset, chips (0.5 = half-chip). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID with nothing written for an argument outside [**dp\_dll\_params\_ok()**](dll__core_8h.md#function-dp_dll_params_ok). 





        

<hr>



### function dp\_dll\_lock\_accumulate 

_Per-sample offset (noise) tap for the always-on lock detector._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_dll_lock_accumulate (
    dp_dll_state_t * s,
    float _Complex d
) 
```



The composition sibling of [**dp\_dll\_accumulate()**](dll__core_8h.md#function-dp_dll_accumulate): correlates the input against the code at this epoch's random off-peak offset (`tap_off` from the prompt), feeding the CFAR noise reference. Call it on the same sample stream as [**dp\_dll\_accumulate()**](dll__core_8h.md#function-dp_dll_accumulate) and BEFORE it (both taps evaluate this sample's dwell-CENTER phase, [**dp\_dll\_tap\_base**](dll__core_8h.md#function-dp_dll_tap_base) — [**dp\_dll\_accumulate()**](dll__core_8h.md#function-dp_dll_accumulate) hasn't advanced the NCO yet, so the two calls see the same phase). A composer that skips this (and [**dp\_dll\_lock\_look()**](dll__core_8h.md#function-dp_dll_lock_look)/dp\_dll\_lock\_epoch()) simply leaves the lock detector idle — locked stays 0, lock\_stat/noise\_est stay 0.




**Parameters:**


* `s` DLL state. Must be non-NULL. 
* `d` One carrier-wiped input sample (same sample as dp\_dll\_accumulate). 




        

<hr>



### function dp\_dll\_lock\_epoch 

_Per-epoch lock-detector housekeeping: re-draw the noise offset._ 
```C++
void dp_dll_lock_epoch (
    dp_dll_state_t * s
) 
```



Call once per code epoch (after the period's [**dp\_dll\_lock\_look()**](dll__core_8h.md#function-dp_dll_lock_look)) so the next epoch's noise tap lands at a fresh random off-peak code phase.




**Parameters:**


* `s` DLL state. Must be non-NULL. 




        

<hr>



### function dp\_dll\_lock\_look 

_Fold one look into the lock detector; clear the offset tap._ 
```C++
void dp_dll_lock_look (
    dp_dll_state_t * s,
    double norm
) 
```



Normalises the prompt and offset accumulators by `norm` (the number of samples integrated into them — one full period for a full-epoch composer), folds the offset power into the CFAR noise reference and the prompt power into the running N-look sum, and — at every n\_looks-th look — forms the statistic R and steps the verify-counted lock detector. Call at each look boundary BEFORE zeroing the correlator accumulators (it reads acc\_p and acc\_o; acc\_o is cleared here). Out of line: per-look rate, never hot.




**Parameters:**


* `s` DLL state. Must be non-NULL. 
* `norm` Samples integrated into acc\_p/acc\_o this look (&gt; 0). 




        

<hr>



### function dp\_dll\_lookback\_segments 

_Derive a principled_ `segments` _count from a max tolerable async-lookback correlation-power loss, instead of hand-picking one._
```C++
size_t dp_dll_lookback_segments (
    size_t tsamps,
    double max_error_db
) 
```



The look-back window starts on a partial's edge, so a data transition can cost it up to one partial of the period, `1/segments` of the correlation power. The count is the fewest partials that keep that loss within `max_error_db:` `ceil(1 / (1 - 10^(-max_error_db / 10)))`, 10 at 0.5 dB (0.46 dB lost at worst).


It depends on the tolerance alone, not on how `tsamps` factors. The partials need not be equal, or whole, numbers of samples: each closes when the code phase crosses the next `sf / segments` chips, so at 3,182 samples a period ten partials hold 318 or 319. A count that had to divide the period gave a prime one 3,023 partials of one sample (doppler#3785).




**Parameters:**


* `tsamps` One code period, in samples (`code_len * sps`): the count's ceiling, since a partial holds at least one. 
* `max_error_db` Maximum tolerable correlation-power loss from splitting the epoch into this many segments (dB, &gt; 0); 0.5 is this project's own validated default. A tolerance finer than one sample gives `tsamps`. 



**Returns:**

Segment count in `[1, tsamps]` (1 if `tsamps` == 0). 
```C++
size_t even  = dp_dll_lookback_segments (3500, 0.5); // 10
size_t prime = dp_dll_lookback_segments (3023, 0.5); // 10
```
 





        

<hr>



### function dp\_dll\_params\_ok 

_The DLL's one domain predicate: the arguments_ [_**dp\_dll\_create()**_](dll__core_8h.md#function-dp_dll_create) _builds a loop from._
```C++
int dp_dll_params_ok (
    size_t code_len,
    double sps,
    double init_chip,
    double bn,
    double zeta,
    double spacing,
    size_t segments
) 
```



`code_len >= 1` and `segments >= 1`; a finite `init_chip` (it is folded, so any finite value is a phase); `bn` and `zeta` inside [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok); and `0 < spacing < code_len/2`, where the early and late taps are distinct  at 0 they coincide, at half the code they meet round the wrap, and a NaN is a phase word nothing can round to (it read 2^62 chips past the end of the code when a tap was a chip count).


[**dp\_dll\_create()**](dll__core_8h.md#function-dp_dll_create) refuses outside it. A composer that builds its DLL through an abort-on-NULL wrapper, or embeds one by value through [**dp\_dll\_init()**](dll__core_8h.md#function-dp_dll_init), calls it first and refuses with its own error (doppler#2103).




**Parameters:**


* `code_len` Code length, chips per period; &gt;= 1. 
* `sps` Samples a chip; finite and &gt;= 1 (fewer aliases the code NCO). 
* `init_chip` Initial prompt code phase, chips; any finite value. 
* `bn` Loop noise bandwidth, normalized to the code-period rate. 
* `zeta` Damping factor. 
* `spacing` Early/late tap offset, chips; 0 &lt; spacing &lt; code\_len / 2. 
* `segments` Partial correlations per code period; &gt;= 1. 



**Returns:**

1 inside the domain, 0 outside it (a NaN is outside). 





        

<hr>



### function dp\_dll\_replica\_word 

_Sub-chip code replica at one tap's phase word._ 
```C++
JM_FORCEINLINE float dp_dll_replica_word (
    const dp_dll_state_t * s,
    uint32_t w
) 
```



The code is treated as held at a fixed 2 samples/chip, sampled at chip-relative positions {0.25, 0.75} (a quarter and three-quarters into each chip) and linearly interpolated at any fractional position — NOT at {0, 0.5}, which would confine the whole linear-interpolation transition zone to one side of each chip boundary (found during the initial port: a real bug, not a cosmetic asymmetry — it broke E/L symmetry around P badly enough to leave a large discriminator offset at perfect lock). Quarter/three-quarter placement centers the transition zone symmetrically on each boundary (spanning `[chip-0.25, chip+0.25)`), and both quarter-chip flat regions are pure `sign(code[chip])` (no table is materialised — the 2x-oversampled index converts straight back to a chip index via `>> 1`, same as an unshifted grid would, only the phase origin moves). A point-sample interpolation, not a dwell-width-aware blend: this replaces the earlier exact matched-filter integral (which varied its blend width with the sample's chip-phase dwell time) with the simpler, validated design from `docs/design/async-dsss-receiver.md` §3.6 — the dwell-integral model was mathematically fancier but did not, on its own, fix the long-run false-lock that motivated this redesign; this one does.


The tap's phase is a PHASE WORD: its code phase as a fraction of one period in 32 bits, the code NCO's own unit, already moved to the grid's origin a quarter chip in ([**dp\_dll\_tap\_base()**](dll__core_8h.md#function-dp_dll_tap_base)). [**dp\_nco\_word\_to\_grid()**](nco__core_8h.md#function-dp_nco_word_to_grid) reads it on the 2\*sf-point grid  the NCO header's grid face, which any table read at an NCO's phase shares  so a tap costs no division, no fmod and no double, which is where the loop's time went when a tap was a chip count in double (doppler#2397).




**Parameters:**


* `s` DLL state (for the code and period length). 
* `w` The tap's phase word, from [**dp\_dll\_tap\_base()**](dll__core_8h.md#function-dp_dll_tap_base) plus a tap offset. 



**Returns:**

Linearly-interpolated ±1 replica value for this tap and sample. 





        

<hr>



### function dp\_dll\_reset 

_Re-seed the loop to its create-time code phase; keep config._ 
```C++
void dp_dll_reset (
    dp_dll_state_t * state
) 
```



Restores the code phase, loop filter, correlator accumulators and lock detector to their post-construction state while preserving the tuned configuration (bn/zeta, spacing, segments, lock geometry). Re-running the same input after a reset therefore reproduces the same tracked state bit-for-bit — the basis of a deterministic replay.




**Parameters:**


* `state` Must be non-NULL. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(21)
>>> code = rng.integers(0, 2, 63).astype(np.uint8)
>>> idx = (np.arange(63 * 4 * 300) * (1 + 3e-4) / 4).astype(
...     np.int64) % 63
>>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
>>> d = Dll(code, sps=4, bn=0.005)
>>> _ = d.steps(x)
>>> first = round(d.code_rate, 6)
>>> d.reset()                     # back to the create-time code phase
>>> _ = d.steps(x)                # same input -> same tracked rate
>>> round(d.code_rate, 6) == first
True
```
 




        

<hr>



### function dp\_dll\_set\_bn 

_Set the loop bandwidth, keeping zeta._ 
```C++
int dp_dll_set_bn (
    dp_dll_state_t * state,
    double val
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `val` New loop noise bandwidth, normalized to the code-period rate. 



**Returns:**

As [**dp\_dll\_configure()**](dll__core_8h.md#function-dp_dll_configure): DP\_OK, or DP\_ERR\_INVALID, changing nothing, outside the loop filter's domain. 





        

<hr>



### function dp\_dll\_set\_coast 

_Hold the loop (1) or run it (0, the default)._ 
```C++
void dp_dll_set_coast (
    dp_dll_state_t * state,
    int coast
) 
```



Coasting, the loop filter takes no update and the discriminator is read but not steered on: on entry the filter is restored to the last [**dp\_dll\_hold\_here()**](dll__core_8h.md#function-dp_dll_hold_here) and, from the next period boundary, the rate is that filter's integrator  the loop's frequency memory, without the proportional term of a steer, which is a phase correction for one interval and held as a rate walks the phase off at chips per second  plus the carrier aid as the caller leaves it. Until that boundary the NCO keeps the last live steer's increment, proportional term included: the walk the hold prevents, bounded to one update interval (an epoch, or a symbol under the symbol aid). The code phase then advances at the held rate, followed to within one phase-word step (2^-32 cycles per sample) of accumulated phase however long the hold: the increment is converted at every period boundary through the same carried remainder as a live steer, so the rate the loop estimated is the rate the hold runs at, and a rate that is not a whole word is the mean of the two words either side of it. The lock detector keeps looking at the prompt, so a signal that returns at that phase is seen. The caller marks the hold point while it knows the loop is genuinely on its signal (the receiver: both of its flags up), so a flag that blips on a passing neighbour does not move it. The reason it exists: a loop left running on noise after its emitter leaves free-runs at whatever the filter holds, sweeps its phase through every other emitter's, and can capture one whose code phase crosses its own slowly enough  measured in the pool's ten-minute soak, a departed receiver followed a neighbour's chips at 44.8 chips per second and its code flag returned sixteen times in fourteen seconds (doppler#1271). The caller decides when: async\_dsss\_receiver coasts while both of its lock flags are down after a lock it once had.




**Parameters:**


* `state` The loop. 
* `coast` 1 to hold, 0 to run. 




        

<hr>



### function dp\_dll\_set\_code\_phase 

_Set the prompt code phase, in chips: the correction a holder applies to a coasting loop._ 
```C++
void dp_dll_set_code_phase (
    dp_dll_state_t * state,
    double chips
) 
```



Moves the code NCO to `chips` (modulo the code length): the loop filter, the rate aid, the lock detector and the symbol-period aid keep their state. Within a period the accumulators of the period in progress finish on the new phase. Across the period wrap  where a holder fed whole periods sits  the move is taken the short way round and the epoch follows it: a put forward across the wrap closes the epoch in progress on the next sample (the wrap it was waiting for has happened), and a put back across it closes nothing until the next wrap (those samples are the tail of an epoch already closed) and starts the epoch there. Either way a put never emits a burst of short partials and never folds a second period into one epoch. This is the other half of [**dp\_dll\_set\_coast()**](dll__core_8h.md#function-dp_dll_set_coast): a coasting loop advances at its held rate, which its 32-bit NCO quantises to a few parts in 10^7  about 0.06 chip per 31 ms block at 5 Mcps (design §12.22)  so whoever holds it on another clock (a searcher's cell, a carrier aid) puts it back where that clock says, once per block, and reads the discriminator between. Nominally at a period boundary; called mid-period it costs that one period's read.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `chips` The prompt's code phase, chips; folded into [0, code\_len). 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 63).astype(np.uint8)
>>> d = Dll(code, sps=4, init_chip=0.0, bn=0.01)
>>> d.set_code_phase(5.25)
>>> round(d.code_phase, 2)
5.25
>>> d.set_code_phase(63.0 + 1.5)      # folded into the period
>>> round(d.code_phase, 2)
1.5
```
 




        

<hr>



### function dp\_dll\_set\_lock\_verify 

_Set the lock detector's verify counts, keeping its thresholds._ 
```C++
int dp_dll_set_lock_verify (
    dp_dll_state_t * state,
    uint32_t n_up,
    uint32_t n_down
) 
```



[**dp\_dll\_configure\_lock()**](dll__core_8h.md#function-dp_dll_configure_lock) derives the declare count from `pfa` and fixes the drop count at 2. A caller that has sized `n_looks` for a target Pd knows the per-decision miss probability `1 - pd`, and det\_verify\_count(1 - pd, budget) is the drop count that holds the false-drop rate under a budget  three consecutive misses for pd = 0.99 at 1e-6 per decision. This sets both counts without touching the thresholds or the noise reference; the running verify counter and the flag restart.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `n_up` Consecutive above-threshold decisions to declare (&gt;= 1). 
* `n_down` Consecutive below-threshold decisions to drop (&gt;= 1). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when either count is 0. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> from doppler.detection import det_verify_count
>>> d = Dll(np.zeros(31, dtype=np.uint8), sps=2, segments=4)
>>> d.set_lock_verify(2, det_verify_count(0.01, 1e-6))
>>> d.locked
False
```
 





        

<hr>



### function dp\_dll\_set\_rate\_aid 

_Set the carrier-aiding code-rate deviation (ratio; 0 = off)._ 
```C++
void dp_dll_set_rate_aid (
    dp_dll_state_t * state,
    double rate_aid
) 
```



A fixed fractional rate bias summed into the sample-and-hold `phase_inc` on top of the loop's own control every epoch  for physically-coupled Doppler, `carrier_offset_hz / carrier_freq_hz`, so the code NCO rides the code-rate dilation the discriminator alone can't pull in at low SNR. Applied continuously across the epoch (via `phase_inc`), not as a phase pulse. The call only stores the aid: it reaches `phase_inc` at the next steer (a period boundary), and until then the NCO runs the increment it already has  the last steer's on a loop that has been running, the nominal `1 / (sf * sps)` on a fresh or seeded one. Calling it every period, as a carrier-aided receiver does, therefore leads the NCO by one update. `code_rate` stays the loop's own observable and is unaffected. A HELD loop ([**dp\_dll\_set\_coast()**](dll__core_8h.md#function-dp_dll_set_coast)) takes the new aid at its next period boundary, where the held rate is converted with the aid in it: a holder that refreshes the Doppler it holds (a searcher-timed receiver's fold) sees the code rate follow, and refreshing it any number of times within a period changes nothing a conversion carries.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `rate_aid` Fractional code-rate deviation (e.g. 8e-6). 0 disables. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(11)
>>> code = rng.integers(0, 2, 63).astype(np.uint8)
>>> delta = 5e-4                                   # code-rate Doppler
>>> idx = (np.arange(63 * 4 * 300) * (1 + delta) / 4).astype(
...     np.int64) % 63
>>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
>>> plain = Dll(code, sps=4, bn=0.05)  # wn 0.09 per period: a ramp of
>>> _ = plain.steps(x)                 # 0.03 chip/period stays in range
>>> round(plain.code_rate, 4)      # loop had to pull the whole Doppler
1.0005
>>> aided = Dll(code, sps=4, bn=0.05)
>>> aided.set_rate_aid(delta)      # feed the Doppler forward instead
>>> _ = aided.steps(x)
>>> round(aided.code_rate, 4)      # loop integrator stays at nominal
1.0
```
 




        

<hr>



### function dp\_dll\_set\_state 

_Restore from_ `blob` _._
```C++
int dp_dll_set_state (
    dp_dll_state_t * state,
    const void * blob
) 
```





**Returns:**

DP\_OK or DP\_ERR\_INVALID. 




**Parameters:**


* `state` Must be non-NULL. 
* `blob` Blob from [**dp\_dll\_get\_state()**](dll__core_8h.md#function-dp_dll_get_state).

The blob is decoded and checked whole before any of `state` is written, so a refusal changes nothing (doppler#2092). Refused: a wrong-object, wrong-version, wrong-size or foreign-endian envelope; a blob whose code length, samples per chip, segment count or symbol-aid geometry (on or off, its ring and hypotheses) is not this instance's; and running fields no live instance carries  a chunk index past the segments, a noise offset outside the code, a non-finite or negative noise guard, and on an aided instance a non-finite period, a window as long as its ring, a best hypothesis past its hypotheses or a last look past the partials counted. The code, the buffers and the telemetry attachment stay this instance's. 


        

<hr>



### function dp\_dll\_set\_steer\_telemetry 

_Attach (or detach) the per-steer telemetry set: the loop filter's outputs at each steer of the symbol-period aid._ 
```C++
int dp_dll_set_steer_telemetry (
    dp_dll_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



[**dp\_dll\_set\_telemetry()**](dll__core_8h.md#function-dp_dll_set_telemetry)'s probes flush once a code epoch, but with the symbol-period aid on ([**dp\_dll\_set\_symbol\_period()**](dll__core_8h.md#function-dp_dll_set_symbol_period)) the loop steers once a symbol window, so those probes hold the last steer. This set is emitted at the steer itself, in aid\_look(): "&lt;prefix&gt;.e" (the discriminator), ".prop" (kp \* e), ".integ" (the filter's integrator), ".ctrl" (what the steer adds to the nominal code rate, code periods a sample, the rate aid excluded) and ".aid" (the rate aid, [**dp\_dll\_set\_rate\_aid()**](dll__core_8h.md#function-dp_dll_set_rate_aid)). A held loop ([**dp\_dll\_set\_coast()**](dll__core_8h.md#function-dp_dll_set_coast)) still emits: its discriminator reads, and its filter outputs are the held ones. With the aid off nothing is emitted: the steer is the epoch's, and the epoch set shows it. Its own context, so a composer that does not ask for it (the despreader) registers and emits nothing more. Observation only: no decision reads it. A record's `n` is the input sample whose arrival closed the window the loop steered on (enable "&lt;prefix&gt;.steer"). 

**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context, or NULL to detach this set. 
* `prefix` Probe-name prefix, e.g. "rx.code.steer". 
* `decim` Emit every decim-th steer; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID (an overlong prefix or a full probe table), the set then detached. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> from doppler.telemetry import Telemetry
>>> code = np.random.default_rng(1).integers(0, 2, 31).astype(np.uint8)
>>> tlm = Telemetry(1 << 12)
>>> d = Dll(code=code, sps=2)
>>> d.set_steer_telemetry(tlm, "code.steer")
>>> sorted(n.split(".")[-1] for n in tlm.probe_names)
['aid', 'ctrl', 'e', 'integ', 'prop']
```
 





        

<hr>



### function dp\_dll\_set\_steer\_telemetry\_on 

[_**dp\_dll\_set\_steer\_telemetry()**_](dll__core_8h.md#function-dp_dll_set_steer_telemetry) _for a Dll inside another object, on that object's enable; see_[_**dp\_dll\_set\_telemetry\_on()**_](dll__core_8h.md#function-dp_dll_set_telemetry_on) _._
```C++
int dp_dll_set_steer_telemetry_on (
    dp_dll_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim,
    int enable
) 
```





**Parameters:**


* `state` As there. 
* `tlm` As there. 
* `prefix` As there. 
* `decim` As there. 
* `enable` The composer's enable, 0 for the block's, or DP\_TLM\_OWN. 



**Returns:**

As there. 





        

<hr>



### function dp\_dll\_set\_symbol\_period 

_Give the loop the data-symbol period, so the lock detector's looks and the code discriminator's windows are coherent over a symbol instead of a quarter-epoch partial._ 
```C++
int dp_dll_set_symbol_period (
    dp_dll_state_t * state,
    double partials_per_symbol
) 
```



In `segments > 1` mode every partial is a look for the code-lock detector ([**dp\_dll\_configure\_lock()**](dll__core_8h.md#function-dp_dll_configure_lock)) and the discriminator sees one epoch through the per-epoch look-back: the smallest integrations the asynchronous data allows when nothing is known about where its transitions fall, and therefore the weakest. This is the same max-power search the per-epoch look-back already runs, lifted to the symbol scale once the symbol PERIOD is known: with `P = partials_per_symbol` the transitions recur every `P` partials, so `ceil(P)` boundary-phase hypotheses each define a transition-free window of `L = min(floor(P) - 1, 4 * segments)` partials per symbol. Each hypothesis accumulates the power of its coherently summed windows (an EMA over the last ~32 symbols); the one with the most power IS the symbol timing, and its windows become the detector's looks and the discriminator's windows. A look then integrates `L` partials coherently  at 1.81 epochs per symbol (1,023 chips at 5 Mcps, 2,700 sym/s) and four partials per epoch, six partials instead of one, 7.8 dB more per look; at the specification's 1.11 epochs, three and 4.8 dB  and never straddles a transition. Size `n_looks` for it with detection.det\_n\_noncoh() over `L * (sf * sps / segments)` samples.


The code loop steers once per symbol, on the early/prompt/late sums over the winning window, instead of once per epoch on the look-back's: the same discriminator on a window half again as long and never across a transition. The loop filter is re-timed to the symbol interval, so `bn` keeps its per-epoch meaning and the tracked rate is continuous across the switch either way  a loop that has pulled in a code Doppler keeps it when the aid is turned on or off. Measured against the per-epoch loop at the operating point (docs/design/async-dsss-receiver-measurements.md §12.5, `validate_dll_aid_jitter`): pull-in about 20% faster, and a code jitter 0.8x the per-epoch loop's above 45 dB-Hz  where the look-back's own handling of the data transitions sets it  and 1.2-1.4x at the 40 dB-Hz floor, where the noise sets it and the window's unused partials cost more than its coherence buys; hundredths of a chip either way. The emitted partial stream is untouched by the aid. The search is blind to WHICH hypothesis is right on any one symbol  it needs no decision and no external timing  so it costs nothing at cold start and follows a slowly drifting symbol clock by itself. `L` is capped at four epochs of partials so a long symbol (a low data rate) does not ask for coherence across more carrier than the wipe-off holds.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `partials_per_symbol` Data-symbol period in emitted partials, `segments * chip_rate / (sf * symbol_rate)`; &gt;= 2. 0 disables (per-partial looks again). 



**Returns:**

DP\_OK; DP\_ERR\_INVALID when `segments <= 1`, or the period is not finite, is negative, is in (0, 2) or is past 2^20 partials, or when the loop's bandwidth is outside the domain at the period's interval or at t = 1 (the gains would overflow)  the rings are sized by the period, and past that they are refused, not allocated (doppler#2103). Exactly 0 turns the aid off; a negative period is refused, not taken as 0. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> code = (np.arange(63) * 7 % 2).astype(np.uint8)
>>> d = Dll(code, sps=2, segments=4)
>>> d.set_symbol_period(7.24)      # 1.81 epochs per symbol, 4 partials/epoch
>>> d.symbol_window                # coherent partials per look
6
>>> d.set_symbol_period(0.0)       # back to per-partial looks
>>> d.symbol_window
0
```
 





        

<hr>



### function dp\_dll\_set\_telemetry 

_Attach (or detach) a telemetry context and register the code loop's probes on it. Registers nine probes, emitted once per code epoch (period) and further thinned by decim: "&lt;prefix&gt;.e" (the early-minus-late envelope discriminator — the loop stress), "&lt;prefix&gt;.rate" (the tracked code rate, chips advanced per nominal chip, ~1.0 at lock —_ [_**dp\_dll\_get\_code\_rate()**_](dll__core_8h.md#function-dp_dll_get_code_rate) _, the loop's own rate, without the carrier aid; a held loop reports its held integrator's), "&lt;prefix&gt;.lock" (the CFAR lock statistic R; compare against the configured threshold), "&lt;prefix&gt;.locked" (the verify-counted lock decision, 0/1 — the lockdet output, so a consumer sees where the declare/drop rule fired without re-deriving it from the statistic) and "&lt;prefix&gt;.nco" (what the code NCO is commanded: the complete loop-filter output, the integrator, the proportional term and the carrier aid, as chips per nominal chip, at the NCO's resolution of one phase-increment step; a held loop's held command), and the two terms the lock statistic is formed from, for its decomposition (#3134): "&lt;prefix&gt;.prompt\_amp" (the epoch's last look's prompt magnitude \|P\|, the signal term) and "&lt;prefix&gt;.offset\_pwr" (that look's offset (noise) tap power \|O\|^2, the noise reference's input, of which R's denominator E\|O\|^2 is the running mean). Both are in the units the statistic is formed in_ _the look's normalized correlation. They are ONE look's terms_ _the epoch's last look_ _not the epoch's sum: with segments &gt; 1 an epoch holds several looks, and R sums \|P\|^2 over n\_looks of them, so R = sqrt(2 sum \|P\|^2 / E\|O\|^2) is rebuilt from these only as their moments (n\_looks E\|P\|^2 over E\|O\|^2), never from one epoch's pair. The last two are the correlation beside the prompt: "&lt;prefix&gt;.early" and "&lt;prefix&gt;.late", the magnitudes of the early and the late tap over the prompt's, all three summed over the window the last ".e" was formed on, so that_`e = (early^2 - late^2) / 2` _where it is not clamped. On a clean signal at lock both read_`4 (1 + s) / (7 + s)` _at a_`spacing` _of half a chip,_`s` _the code's own correlation one chip apart: 0.57 for a code that has none, 0.54 for the CCSDS 415.1-B-1 Gold code, whose is -65 / 1023. The replica changes sign over half a chip, which rounds the correlation's peak to 7/8. The loop holds the two equal, so an echo within a chip shows as both above that, and as one against the other while the loop is held. Noise adds to both. Passing NULL detaches._
```C++
int dp_dll_set_telemetry (
    dp_dll_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



A record's `n` is the input sample whose arrival closed the code period, whatever blocks the input came in: the probes are on the enable "&lt;prefix&gt;.epoch", numbered from the attach, and from a reset or a restored state on. `decim` keeps the periods whose number it divides. "&lt;prefix&gt;.locked" is a flag and is recorded when it changes, not at every period ([**dp\_tlm\_probe\_state()**](dp__tlm__core_8h.md#function-dp_tlm_probe_state)). Setup path, never hot: call before the producer thread starts stepping; the context is borrowed and must outlive the attachment (SPSC rules in [**dp\_tlm/dp\_tlm\_core.h**](dp__tlm__core_8h.md)). 

**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "code" or "ch0.code". 
* `decim` Emit every decim-th epoch; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when the probe table cannot take all nine probes (the attach fails whole; the object stays detached). 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> code = np.zeros(31, dtype=np.uint8)
>>> d = Dll(code=code, sps=2)
>>> d.set_telemetry(tlm, "code")
>>> sorted(tlm.probe_names)
['code.e', 'code.early', 'code.late', 'code.lock', 'code.locked', 'code.nco', 'code.offset_pwr', 'code.prompt_amp', 'code.rate']
>>> x = np.ones(31 * 2 * 50 + 31, dtype=np.complex64)  # 50.5 periods
>>> _ = d.steps(x)
>>> recs = tlm.read_dict()   # of a value, one per code epoch
>>> len(recs["code.e"]), len(recs["code.lock"])
(50, 50)
>>> len(recs["code.locked"])   # of a flag, its first and each change
1
```
 





        

<hr>



### function dp\_dll\_set\_telemetry\_on 

[_**dp\_dll\_set\_telemetry()**_](dll__core_8h.md#function-dp_dll_set_telemetry) _for a Dll inside another object: its probes go on an enable that object registered._
```C++
int dp_dll_set_telemetry_on (
    dp_dll_state_t * state,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim,
    int enable
) 
```



The Dll's records are at the sample of the composer's event ([**dp\_tlm\_event\_t**](structdp__tlm__event__t.md)). With enable 0, the block's, they carry the block's index.




**Parameters:**


* `state` Must be non-NULL. 
* `tlm` Telemetry context to attach, or NULL to detach. 
* `prefix` Probe-name prefix, e.g. "rx.code". 
* `decim` Emit every decim-th epoch; &gt;= 1. 
* `enable` The composer's enable, 0 for the block's, or DP\_TLM\_OWN for what [**dp\_dll\_set\_telemetry()**](dll__core_8h.md#function-dp_dll_set_telemetry) does. 



**Returns:**

As [**dp\_dll\_set\_telemetry()**](dll__core_8h.md#function-dp_dll_set_telemetry); also DP\_ERR\_INVALID on an enable the context never issued. 





        

<hr>



### function dp\_dll\_state\_bytes 

_Serialized-state byte size._ 
```C++
size_t dp_dll_state_bytes (
    const dp_dll_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

Bytes: envelope + struct snapshot + the segments &gt; 1 and symbol-aid buffers this instance holds. 





        

<hr>



### function dp\_dll\_steer 

_The code discriminator, its filter and the NCO steer_  _the ONE steer both correlation paths call (doppler#1280)._
```C++
JM_FORCEINLINE  JM_HOT void dp_dll_steer (
    dp_dll_state_t * s,
    double ep,
    double lp,
    double pp
) 
```



Runs the power-domain non-coherent early-minus-late discriminator `0.5 * (|E|^2 - |L|^2) / |P|^2` on the given powers (the prompt power is the normalizing "signal + noise power" reference  the validated design from `docs/design/async-dsss-receiver.md` §3.6, not a magnitude-domain `(|E|-|L|)/(|E|+|L|)` ratio), clamps it, records it (`last_error`, the `.e` probe, and the running sum [**dp\_dll\_take\_error()**](dll__core_8h.md#function-dp_dll_take_error) reads), and then  unless the loop is held ([**dp\_dll\_set\_coast()**](dll__core_8h.md#function-dp_dll_set_coast))  filters it and steers `phase_inc` (sample-and-hold, constant until the next call) from BOTH the integrator and the proportional term, spread smoothly across the whole next update interval rather than kicked directly into `phase`. Two things were tried and rejected while porting this design: (1) folding the loop filter's full combined control (`integ + kp*e`) into `phase_inc` as a single rate (mirroring `symsync_core.h`) massively over-corrects  a rate held for a whole `sf*sps`-sample period turns a `kp*e`-chip correction into a `kp*e*sf`-chip one, unstable at any non-tiny `bn`; (2) kicking `phase` directly once per period (mirroring `costas_core.c`) is unsafe right after a wrap (when `phase` is near zero)  a negative kick pushes phase backward across the just-crossed boundary, and the very next sample's forward step re-crosses it, registering a second, spurious wrap.


How the filter's two terms reach `phase_inc` and `code_rate` is the state's gain table (`ctrl_i`, `ctrl_p`, `rate_i`, `rate_p`, set by segments at configuration and scaled by `inv_upd` when the symbol aid re-times the update): the coherent full-epoch loop (`segments == 1`) applies both terms as chips per epoch, so the filter's output is a unit-gain control and `bn` is the loop's, as [**loop\_filter\_core.h**](loop__filter__core_8h.md)'s contract states; the partial-correlation loop (`segments > 1`) treats the filter's output as chips over `sps`. Until this function existed each path carried its own copy of the discriminator and steer, and a fix to one (the coast hold, design §12.22) did not reach the other. The gain tables are kept as data.


The NCO free-runs at its own nominal rate (`1/tsamps` cycles/sample, set once in seed() and never touched directly); this function only ever computes a pure correction (`ctrl`, built entirely from the loop filter's terms  no "1.0"/nominal anywhere in it) and adds it on top when steering `phase_inc`, beside the rate aid. Keeping the control path free of the nominal rate is what lets a second correction source sum in cleanly, and is what `code_rate` (a _public_, ratio-form observable  1.0 = nominal, unrelated to how phase\_inc is actually steered) must never be substituted for internally. Inline; no division.




**Parameters:**


* `s` DLL state. Must be non-NULL. 
* `ep` Early power \|E\|^2 over the update's window. 
* `lp` Late power \|L\|^2. 
* `pp` Prompt power \|P\|^2 (the reference), on the same scale. 




        

<hr>



### function dp\_dll\_steps 

_Correlate a carrier-wiped block against the local code and steer the code NCO once per code period._ 
```C++
size_t dp_dll_steps (
    dp_dll_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    size_t max_out
) 
```



The Python face of the loop. Each code period the early/prompt/late correlators dump, the power-domain early-minus-late discriminator runs, and the fixed-point code-phase NCO is re-steered; the prompt correlator value is emitted as one output symbol per period (or `segments` partial prompts per period when `segments > 1`). At `segments > 1` each emitted partial is its window's prompt sum over the samples it spans, divided by a slowly tracked level  a running mean of the period's look-back magnitude over DP\_DLL\_OUT\_LEVEL\_PERIODS (32) periods  so the output sits near unit amplitude at any input gain, which the timing detectors downstream assume. Never by the period's own magnitude: that divisor carries the period's own noise, and it made the despread error non-circular and cost the error rate (doppler#2495). The level settles to 1% 146 periods after a step in the input's level or a put of the code phase, and the output's scale follows the step until then; over the first periods after create or reset the level is their plain mean, so it is not yet slow. The discriminator's early, late and prompt are coherent sums over its window  one code period, or with [**dp\_dll\_set\_symbol\_period()**](dll__core_8h.md#function-dp_dll_set_symbol_period) the transition-free window of a symbol  and it takes their powers. So the loop is blind to the carrier's phase but not to its frequency: a residual `df` costs a window of `T` seconds `sinc^2(df * T)` of its power, and a whole `1/T` cycle nulls it. Wipe the carrier before this call: AsyncDsssReceiver runs its carrier loop upstream of its Dll and hands the same estimate to [**dp\_dll\_set\_rate\_aid()**](dll__core_8h.md#function-dp_dll_set_rate_aid). Symbol-timing recovery runs downstream, on this output. Returned blocks are block-size invariant and safe to keep across calls (a block still referenced is never overwritten, jm gh-437).




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `x` Carrier-wiped input samples (one contiguous block). 
* `x_len` Number of input samples. 
* `out` Output buffer for the emitted prompt symbols. 
* `max_out` Capacity of `out` in elements, at least [**dp\_dll\_steps\_max\_out()**](dll__core_8h.md#function-dp_dll_steps_max_out) for `x_len:` emission stops there (memory-safe). 



**Returns:**

Number of prompt symbols written — one per completed code period (`segments` per period when `segments > 1`) — up to `max_out`. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(1)
>>> code = rng.integers(0, 2, 31).astype(np.uint8)
>>> chip = np.where(code & 1, -1.0, 1.0)    # BPSK spreading code
>>> one = np.repeat(chip, 2)                # one period: 31 chips x 2
>>> x = np.concatenate([np.tile(one, 40), one[:31]])  # 40.5 periods
>>> d = Dll(code=code, sps=2)
>>> sym = d.steps(x.astype(np.complex64))   # one prompt per period
>>> len(sym)                                # the half period ends mid-period
40
>>> sym.dtype
dtype('complex64')
>>> round(float(np.mean(sym.real[-10:])), 1)  # despread to a clean +1
1.0
>>> round(d.code_rate, 3)                   # locked at nominal rate
1.0
```
 





        

<hr>



### function dp\_dll\_steps\_max\_out 

_The most partials one_ [_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _call on_`x_len` _samples can emit: the capacity to size its_`out` _from._
```C++
size_t dp_dll_steps_max_out (
    dp_dll_state_t * state,
    size_t x_len
) 
```



`segments x min(x_len, floor(2 x_len / P) + 1)`, with `P = sf x sps` the code period in samples (a real number: a period need not be a whole number of samples). A code period closes when the code NCO's phase wraps forward, and a close emits the period's `segments` partials together (one prompt at `segments` 1). The terms:



* `floor(2 x_len / P) + 1` closes: a call that begins just before a wrap closes a period at its first sample, then one every `P / 2` samples at most. The 2 is headroom for a loop that is tracking, or pulling in near nominal (a locked loop sits within 1e-4 of it); it is not a limit the Dll enforces, which has no rate clamp, and it is not a tracking-free guarantee: a loop that is acquiring or re-acquiring can change its rate wildly and slip cycles, so no rate is assumed to hold there. It needs no carried phase: the +1 is the worst carried phase.
* `min(x_len, ...)`: one wrap a sample at most, because the increment is a 32-bit word. A call of 0 samples emits nothing.




The hard ceiling, which holds at any rate and in any loop state: an epoch closes at most once per input sample, so `segments x x_len` partials are never exceeded. A caller that must not lose a partial under any loop state sizes to that, and pays for it in memory: a call of 1e6 samples at 127 chips, 2 samples per chip and 8 segments is 8,000,000 partials (64 MB of complex64) against this bound's 63,000 (0.5 MB), 127 times as much.


Sizing `max_out` from this keeps a tracking loop's call from ever having to stop. A call that must emit more than its `max_out`  a capacity below the bound, or a loop past the headroom  stops there without writing out of range and drops the rest: with the bound it is the caller's error, and past the headroom it is the price of a rate the bound does not assume. A Debug build (no `NDEBUG`) tells the two apart: an emission refused when `max_out` is at least this bound and the loop's code rate has stayed within twice nominal all call means the bound itself is wrong, and aborts (#3282). A Release build compiles the check away.


Held by test\_dll\_core.c: a one-sample call that completes a carried period at `segments` 4 emits all four partials, random call lengths at `segments` 1, 4 and 8 and at 2, 2.2 and 3.4219 samples per chip never exceed it, and a code rate of 1.9 times nominal does not either.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `x_len` Number of input samples the call will be given. 



**Returns:**

The bound, in partials; 0 for `x_len` 0. 





        

<hr>



### function dp\_dll\_symbol\_period\_ok 

_Whether_ [_**dp\_dll\_set\_symbol\_period()**_](dll__core_8h.md#function-dp_dll_set_symbol_period) _takes_`partials_per_symbol` _as a period to turn the symbol aid ON._
```C++
int dp_dll_symbol_period_ok (
    size_t segments,
    double partials_per_symbol
) 
```



`segments > 1`, and a finite period from 2 up to 2^20 partials: the rings and hypotheses are allocated per period, and past 2^20 they are refused rather than sized. A composer that derives a period from its configuration checks it here at create, so the period it sets mid-stream is never refused (doppler#2103).


This predicate covers the period alone. [**dp\_dll\_set\_symbol\_period()**](dll__core_8h.md#function-dp_dll_set_symbol_period) also refuses a bandwidth whose loop gains overflow at the period's interval (the bandwidth domain, checked at that interval and at t = 1), so a composer that must never see a mid-stream refusal checks the gains with [**dp\_loop\_filter\_params\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_params_ok) at `partials_per_symbol / segments` as well.




**Parameters:**


* `segments` The DLL's partial correlations per period; must be &gt; 1. 
* `partials_per_symbol` Symbol period, in partials; 2 to 2^20. 



**Returns:**

1 if the period turns the aid on, 0 otherwise. 





        

<hr>



### function dp\_dll\_take\_error 

_Take the discriminator's running sum: the steers since the last take, their sum, both zeroed._ 
```C++
size_t dp_dll_take_error (
    dp_dll_state_t * state,
    double * sum
) 
```



Every steer adds its clamped discriminator to a running sum, coasting or not. A holder correcting a coasting loop on another clock (a searcher-timed receiver, design §12.22-12.24) reads the sum once per interval, divides by the count for the block mean, moves the loop by a gain times it ([**dp\_dll\_set\_code\_phase()**](dll__core_8h.md#function-dp_dll_set_code_phase)), and the next interval starts from zero. The count is the number of steers  one per epoch on the coherent full-epoch path, one per symbol window on the symbol-aided partial path  so the mean is over the same updates the loop itself would have filtered. Zero steers leaves `*sum` at 0 and returns 0.




**Parameters:**


* `state` DLL state. Must be non-NULL. 
* `sum` Written with the sum of the steers taken (non-NULL). 



**Returns:**

The number of steers taken. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 63).astype(np.uint8)
>>> idx = (np.arange(63 * 4 * 200 + 126) // 4) % 63
>>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
>>> d = Dll(code, sps=4, init_chip=0.15, bn=0.005)   # 0.15 chip off
>>> _ = d.steps(x)                        # 200.5 periods: the loop pulls in
>>> m = d.take_error_mean()               # the 200 steers' mean
>>> 0.0 < abs(m) < 0.5                    # the pull-in's transient
True
>>> import math
>>> math.isnan(d.take_error_mean())       # taken: nothing left
True
```
 





        

<hr>



### function dp\_dll\_take\_error\_mean 

[_**dp\_dll\_take\_error()**_](dll__core_8h.md#function-dp_dll_take_error) _as one number: the mean of the steers taken, or NaN when none were_ _the Python face of the primitive._
```C++
double dp_dll_take_error_mean (
    dp_dll_state_t * state
) 
```



The block-mean discriminator a holder corrects a coasting loop on ([**dp\_dll\_set\_code\_phase()**](dll__core_8h.md#function-dp_dll_set_code_phase)), read once per interval; each read starts the next interval's sum from zero.




**Parameters:**


* `state` DLL state. Must be non-NULL. 



**Returns:**

The mean of the steers since the last take; NaN when there were none. 
```C++
>>> import numpy as np
>>> from doppler.track import Dll
>>> rng = np.random.default_rng(3)
>>> code = rng.integers(0, 2, 63).astype(np.uint8)
>>> idx = (np.arange(63 * 4 * 200 + 126) // 4) % 63
>>> x = np.where(code[idx] & 1, -1.0, 1.0).astype(np.complex64)
>>> d = Dll(code, sps=4, init_chip=0.15, bn=0.005)   # 0.15 chip off
>>> _ = d.steps(x)                        # 200.5 periods: the loop pulls in
>>> m = d.take_error_mean()               # the 200 steers' mean
>>> 0.0 < abs(m) < 0.5                    # the pull-in's transient
True
>>> import math
>>> math.isnan(d.take_error_mean())       # taken: nothing left
True
```
 





        

<hr>



### function dp\_dll\_tap\_base 

_This sample's prompt tap as a phase word: its dwell CENTER (_ [_**dp\_nco\_dwell\_center()**_](nco__core_8h.md#function-dp_nco_dwell_center) _, the zero-order-hold rule), on the replica grid's origin._
```C++
JM_FORCEINLINE uint32_t dp_dll_tap_base (
    const dp_dll_state_t * s
) 
```



The result is the code NCO's own phase word, so it wraps over the period as the word overflows, less `tap_grid`, the quarter chip that puts it on [**dp\_dll\_replica\_word()**](dll__core_8h.md#function-dp_dll_replica_word)'s grid. Every other tap is this plus a constant word: `tap_spacing` either side for early and late, `tap_off` for the noise tap.




**Parameters:**


* `s` DLL state. 



**Returns:**

The prompt tap's phase word. 





        

<hr>



### function dp\_dll\_tlm\_cols 

_Name the columns_ [_**dp\_dll\_tlm\_row()**_](dll__core_8h.md#function-dp_dll_tlm_row) _left and convert them to the probes' units, in place._
```C++
void dp_dll_tlm_cols (
    const dp_dll_state_t * s,
    int32_t * id,
    double * v,
    size_t stride,
    size_t n
) 
```





**Parameters:**


* `s` Must be non-NULL. 
* `id` Receives the probe id of each column, -1 for one that is no probe. 
* `v` The first row's first Dll column. 
* `stride` Values from one row to the next. 
* `n` Rows. 




        

<hr>



### function dp\_dll\_tlm\_flush 

_Report the code period just closed: a block of one event._ 
```C++
void dp_dll_tlm_flush (
    const dp_dll_state_t * s
) 
```



For a caller that steps the loop itself, once a period. On an enable of its own the event is on the first sample of the last [**dp\_tlm\_event\_take()**](dp__tlm__core_8h.md#function-dp_tlm_event_take).




**Parameters:**


* `s` Must be non-NULL; detached, this does nothing. 




        

<hr>



### function dp\_dll\_tlm\_row 

_The telemetry row of the code period just closed._ 
```C++
JM_FORCEINLINE void dp_dll_tlm_row (
    const dp_dll_state_t * s,
    double * v
) 
```



What a kernel leaves of a code period: the fields as the loop holds them, a column for each probe in the order of [**dp\_dll\_tlm\_cols()**](dll__core_8h.md#function-dp_dll_tlm_cols), which names and converts them after the kernel. An object that runs this part inside its own loop puts them in its own row.




**Parameters:**


* `s` Must be non-NULL. 
* `v` Receives [**DP\_DLL\_TLM\_COLS**](dll__core_8h.md#define-dp_dll_tlm_cols) values. 




        

<hr>



### function dp\_dll\_update 

_Per-period code discriminator + loop update + NCO steer on the dumped accumulators (the coherent full-epoch path)._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_dll_update (
    dp_dll_state_t * s
) 
```



Takes the powers of `acc_e`/`acc_l`/`acc_p` and hands them to [**dp\_dll\_steer()**](dll__core_8h.md#function-dp_dll_steer). Call this at a period boundary ([**dp\_dll\_accumulate()**](dll__core_8h.md#function-dp_dll_accumulate) returned 1) after reading the prompt, then the caller resets the accumulators. The period wrap itself is NOT handled here  it falls out of [**dp\_dll\_accumulate()**](dll__core_8h.md#function-dp_dll_accumulate)'s own NCO advance (which wraps mod 2^32 on its own). Inline.




**Parameters:**


* `s` DLL state. Must be non-NULL.



**Note:**

C only: the body uses the C99 complex library (cabsf), which C++ does not have ([**dp\_complex.h**](dp__complex_8h.md), "From C++"). A C++ caller steers with [**dp\_dll\_steer()**](dll__core_8h.md#function-dp_dll_steer) on powers it computes, or runs the block API. 





        

<hr>
## Macro Definition Documentation





### define DP\_DLL\_AID\_MAX\_PERIOD 

_The longest symbol period, in partials, the symbol aid takes._ 
```C++
#define DP_DLL_AID_MAX_PERIOD `1048576.0`
```



Its rings and hypotheses are allocated per period, so a period past this is refused rather than sized: at 2^20 the rings are already 128 MiB, and a NaN or an absurd period used to reach dp\_xcalloc with 2^63 and abort the process (doppler#2103). No link comes near it: 2^20 partials is 16384 code epochs a symbol even at 64 segments. A composer that builds a chain from a symbol period bounds it here too (AsyncDsssReceiver). 


        

<hr>



### define DP\_DLL\_DISC\_CLAMP 

```C++
#define DP_DLL_DISC_CLAMP `1.0`
```



Clamp on the discriminator output \|e\| before it reaches the loop filter. The old magnitude-domain discriminator (\|E\|-\|L\|)/(\|E\|+\|L\|) was always inherently bounded in `[-1, 1]` (\|E\|-\|L\| &lt;= \|E\|+\|L\| identically); the power-domain 0.5\*(Ep-Lp)/Pp form is NOT  a data transition landing badly enough to collapse the prompt power Pp near zero (the lookback failing to find a clean candidate that epoch, a real, reachable case, not a hypothetical one  observed directly while porting this design) can blow e up arbitrarily, injecting a huge phase nudge that cascades into a runaway. Clamping restores the old design's inherent safety property without changing behaviour in the overwhelming common case (\|e\| well under 1 at any reasonable lock). 


        

<hr>



### define DP\_DLL\_EPS 

```C++
#define DP_DLL_EPS `1e-12`
```



Numerical guard added to the prompt power \|P\|^2 that divides the discriminator, so a zero prompt cannot divide by zero; also the floor on the noise EMA that divides the lock statistic (not tunable). 


        

<hr>



### define DP\_DLL\_OUT\_LEVEL\_PERIODS 

```C++
#define DP_DLL_OUT_LEVEL_PERIODS `32u`
```



The `segments > 1` output's level: the code periods its running mean of the look-back magnitude spans (doppler#2495). Each period's partials are divided by that slowly tracked level, so the output sits near unit amplitude at any input gain  the level every timing detector downstream assumes, which MpskReceiver's AGC, 20x slower than its own loops, cannot set from scratch  and never by the period's own magnitude, whose noise is the period's own. The number is a choice inside a band, both ends set by a measurement or a count:
* slow enough: the current period enters the level with weight 1/N, and the in-phase error is compressed against the quadrature as that weight grows. Measured by test\_dll\_core.c's section 11 harness (a period SNR of 3 dB, 20,000 periods), the compression is -2.29 dB at N = 1 (the period's own magnitude, which cost the receiver 0.2 dB of error rate), -1.18 at 2, -0.54 at 4, -0.23 at 8, -0.08 at 16 and -0.01 at 32: about halving with each doubling. Holding it under 0.15 dB, about the counting noise of that measurement, needs N &gt;= 16.
* fast enough: after a step in level the error decays as (1 - 1/N)^n, to 1% at n = ln 100 / -ln(1 - 1/N), about 4.6 N periods. Settling inside a third of the 185 ms data-free block (555 periods at the specification's (docs/design/async-dsss-receiver.md) 3.069 Mcps), and far ahead of MpskReceiver's AGC, needs N &lt;= 40. N = 32 is inside the band 16..40, a power of two; the 1% settle is then 146 periods, 49 ms at the specification. Until N periods have accrued the level is their plain mean, so the first output already carries a level, but not a slow one: the first period is divided by its own magnitude (section 3.6 of docs/design/async-dsss-receiver.md says how that is formed), and the current period weighs 1/n, so the compression the band bounds holds only once about 16 periods have accrued, 5 ms at the specification. 




        

<hr>



### define DP\_DLL\_STATE\_MAGIC 

_State-blob magic for the DLL (FourCC "DLL ")._ 
```C++
#define DP_DLL_STATE_MAGIC `DP_FOURCC ('D','L','L',' ')`
```




<hr>



### define DP\_DLL\_STATE\_VERSION 

_DLL blob layout version; the trailing comment is its history._ 
```C++
#define DP_DLL_STATE_VERSION `/* multi line expression */`
```




<hr>



### define DP\_DLL\_TLM\_COLS 

```C++
#define DP_DLL_TLM_COLS `10`
```



The columns of a code loop's row, once a code period: its nine probes, and the prompt power two of them are over. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dll/dll_core.h`

