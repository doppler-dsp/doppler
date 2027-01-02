

# File mpsk\_rx\_loops.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**mpsk\_receiver**](dir_7dd9db0064eee02f2344cc7ae60c611e.md) **>** [**mpsk\_rx\_loops.h**](mpsk__rx__loops_8h.md)

[Go to the source code of this file](mpsk__rx__loops_8h_source.md)

_The two loops an M-PSK receiver closes, independent of its front end._ [More...](#detailed-description)

* `#include "doppler/agc/agc_core.h"`
* `#include "doppler/viterbi/viterbi_core.h"`
* `#include "doppler/carrier_nda/carrier_nda_core.h"`
* `#include "doppler/clib_common.h"`
* `#include "doppler/dp_state.h"`
* `#include "doppler/jm_perf.h"`
* `#include "doppler/lockdet/lockdet_core.h"`
* `#include "doppler/loop_filter/loop_filter_core.h"`
* `#include "doppler/mpsk/mpsk_core.h"`
* `#include "doppler/ratesync/ratesync_core.h"`
* `#include "doppler/dp_tlm/dp_tlm_core.h"`
* `#include "doppler/dp_complex.h"`
* `#include <math.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) <br>_The receiver's loops: timing, carrier, demapper._  |
| struct | [**dp\_mpsk\_rx\_tlm\_t**](structdp__mpsk__rx__tlm__t.md) <br>_Telemetry attachment for the receiver's own seven probes._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**mpsk\_\_rx\_\_loops\_8h\_1a61dadd085c1777f559549e05962b2c9e**](#enum-mpsk__rx__loops_8h_1a61dadd085c1777f559549e05962b2c9e)  <br>_Matched-filter pulse shape. Aliases of the cascade's own vocabulary so one set of names covers the whole family._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_mpsk\_rx\_agc\_bn**](#function-dp_mpsk_rx_agc_bn) (double bn\_carrier, double bn\_timing, double ratio) <br>_Front-end AGC loop bandwidth:_ `ratio` _times the slower loop._ |
|  void | [**dp\_mpsk\_rx\_config\_carrier**](#function-dp_mpsk_rx_config_carrier) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l) <br>_Size the carrier loop filter for its update rate._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) size\_t | [**dp\_mpsk\_rx\_derive\_m\_out**](#function-dp_mpsk_rx_derive_m_out) (double cap, int strict) <br>_Terminal outputs per symbol, derived: the largest even count in 2..8 the caller's own rate constraint allows._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_mpsk\_rx\_disc**](#function-dp_mpsk_rx_disc) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, float \_Complex z) <br>_Run the NDA discriminator on one on-time strobe._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**dp\_mpsk\_rx\_fold**](#function-dp_mpsk_rx_fold) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, const float \_Complex \* ys, size\_t n, float \_Complex \* y\_out, int ted, const double \* pos, double \* pos\_out) <br>_Fold one front end's burst of outputs into both loops._  |
|  double | [**dp\_mpsk\_rx\_freq\_est**](#function-dp_mpsk_rx_freq_est) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l) <br>_Tracked carrier offset in cycles/sample at the LO's rate — the loop's own estimate, excluding the front end's configured centre._  |
|  void | [**dp\_mpsk\_rx\_lock\_reset**](#function-dp_mpsk_rx_lock_reset) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l) <br>_Start the carrier lock again: no statistic, no block, unlocked._  |
|  void | [**dp\_mpsk\_rx\_loops\_get\_state**](#function-dp_mpsk_rx_loops_get_state) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, void \* blob) <br>_Serialize the loops' mutable state into_ `blob` _._ |
|  void | [**dp\_mpsk\_rx\_loops\_init**](#function-dp_mpsk_rx_loops_init) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, int m, double sps, double lo\_sps, size\_t m\_out, double bn\_carrier, double zeta, double bn\_timing, double bn\_agc\_ratio, int ted, double lock\_thresh, int differential) <br>_Initialise the loops in place (no allocation)._  |
|  void | [**dp\_mpsk\_rx\_loops\_reset**](#function-dp_mpsk_rx_loops_reset) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l) <br>_Re-seed both loops to their post-init state; keep configuration._  |
|  int | [**dp\_mpsk\_rx\_loops\_set\_state**](#function-dp_mpsk_rx_loops_set_state) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, const void \* blob) <br>_Restore the loops' mutable state from_ `blob` _._ |
|  size\_t | [**dp\_mpsk\_rx\_loops\_state\_bytes**](#function-dp_mpsk_rx_loops_state_bytes) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l) <br>_Bytes_ [_**dp\_mpsk\_rx\_loops\_get\_state()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_loops_get_state) _writes._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int | [**dp\_mpsk\_rx\_m\_out\_ok**](#function-dp_mpsk_rx_m_out_ok) (double cap, size\_t m\_out, int strict) <br>_Is_ `m_out` _a terminal-output count a chain bounded by_`cap` _can be built with? The validity rule_[_**dp\_mpsk\_rx\_derive\_m\_out()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_derive_m_out) _derives inside, ONE home for both._ |
|  void | [**dp\_mpsk\_rx\_set\_freq\_est**](#function-dp_mpsk_rx_set_freq_est) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, double val) <br>_Overwrite the tracked carrier offset (cycles/sample at the LO's rate) so the next output de-rotates by exactly_ `val` _._ |
|  int | [**dp\_mpsk\_rx\_set\_telemetry**](#function-dp_mpsk_rx_set_telemetry) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim) <br>_Attach (or detach) telemetry across both loops; see_ [_**dp\_mpsk\_receiver\_set\_telemetry()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_telemetry) _, which forwards here._ |
|  int | [**dp\_mpsk\_rx\_set\_telemetry\_on**](#function-dp_mpsk_rx_set_telemetry_on) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* tlm, const char \* prefix, uint32\_t decim, int enable) <br>[_**dp\_mpsk\_rx\_set\_telemetry()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_set_telemetry) _on an enable of the owner's; see_[_**dp\_mpsk\_receiver\_set\_telemetry\_on()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_telemetry_on) _, which forwards here._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) void | [**dp\_mpsk\_rx\_steer**](#function-dp_mpsk_rx_steer) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, double pe) <br>_Filter a carrier phase error and update_ `freq_ctrl` _._ |
|  int | [**dp\_mpsk\_rx\_symbol\_to\_bits**](#function-dp_mpsk_rx_symbol_to_bits) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, float \_Complex y, uint8\_t \* bits) <br>_Slice one recovered symbol to its log2(M) hard bits (LSB-first)._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) [**JM\_HOT**](jm__perf_8h.md#define-jm_hot) int | [**dp\_mpsk\_rx\_take\_output**](#function-dp_mpsk_rx_take_output) ([**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, float \_Complex y, float \_Complex \* sym, int ted) <br>_Fold one terminal-stage output into both loops._  |
|  void | [**dp\_mpsk\_rx\_tlm\_cols**](#function-dp_mpsk_rx_tlm_cols) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, int32\_t \* id, double \* v, size\_t stride, size\_t n) <br>_Name the columns_ [_**dp\_mpsk\_rx\_tlm\_row()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_tlm_row) _left and convert them to the probes' units, in place._ |
|  void | [**dp\_mpsk\_rx\_tlm\_flush**](#function-dp_mpsk_rx_tlm_flush) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, float \_Complex y) <br>_Report the symbol just recovered, both loops': a block of one event._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_mpsk\_rx\_tlm\_row**](#function-dp_mpsk_rx_tlm_row) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l, float \_Complex y, double \* v) <br>_The telemetry row of the symbol just recovered, both loops'._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) double | [**dp\_mpsk\_rx\_updates\_per\_symbol**](#function-dp_mpsk_rx_updates_per_symbol) (const [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md) \* l) <br>_How many times per symbol the carrier loop updates._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_MPSK\_RX\_AGC\_ALPHA**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_agc_alpha)  `0.01`<br> |
| define  | [**DP\_MPSK\_RX\_AGC\_BW\_RATIO**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_agc_bw_ratio)  `0.05`<br> |
| define  | [**DP\_MPSK\_RX\_AGC\_RATIO\_DEFAULT**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_agc_ratio_default)  `[**DP\_MPSK\_RX\_AGC\_BW\_RATIO**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_agc_bw_ratio)`<br>_AGC bandwidth ratio, derived: 20x slower than the slowest loop it feeds. The RATIO is the part that is not negotiable (see the block above); the value is_ `DP_MPSK_RX_AGC_BW_RATIO` _, and it is a parameter only because the right separation depends on how fast the channel's LEVEL moves against its phase and timing. Zero asks for the default rather than being rejected._ |
| define  | [**DP\_MPSK\_RX\_LOCK\_DOWN**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_lock_down)  `0.8`<br> |
| define  | [**DP\_MPSK\_RX\_LOCK\_N\_DOWN**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_lock_n_down)  `32u`<br> |
| define  | [**DP\_MPSK\_RX\_LOCK\_N\_UP**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_lock_n_up)  `8u`<br> |
| define  | [**DP\_MPSK\_RX\_LOCK\_THRESH\_DEFAULT**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_lock_thresh_default)  `0.4999`<br>_Lock threshold, derived:_ `sigma_H0 * eta(Pfa)` _at_`Pfa = 5e-6` _._ |
| define  | [**DP\_MPSK\_RX\_LOOPS\_STATE\_MAGIC**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_loops_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('M', 'R', 'X', 'L')`<br> |
| define  | [**DP\_MPSK\_RX\_LOOPS\_STATE\_VERSION**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_loops_state_version)  `10u /\* v10: the timing loop's settle test (#4098); v9: the block lock (#4040); v8: LockDet's stated rates (#4046) \*/`<br> |
| define  | [**DP\_MPSK\_RX\_M\_OUT\_DEFAULT**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_m_out_default)  `8`<br> |
| define  | [**DP\_MPSK\_RX\_NUM\_PHASES**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_num_phases)  `1024u`<br> |
| define  | [**DP\_MPSK\_RX\_NUM\_PHASES\_DEFAULT**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_num_phases_default)  `64u`<br>_Matched-filter bank arms, derived: the measured saturation point._  |
| define  | [**DP\_MPSK\_RX\_TLM\_COLS**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_tlm_cols)  `(7 + [**DP\_RATESYNC\_TLM\_COLS**](ratesync__core_8h.md#define-dp_ratesync_tlm_cols) + 4)`<br> |
| define  | [**DP\_MPSK\_RX\_ZETA\_DEFAULT**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_zeta_default)  `0.70710678118654752`<br>_Loop damping, derived:_ `1/sqrt(2)` _, underdamped (1.0 is critical)._ |

## Detailed Description


Everything a receiver does _after_ its down-converter emits a terminal-stage output: the symbol-timing loop, the carrier loop, and the slicer/demapper state. It owns no filter, no NCO and no cascade — it consumes matched-filtered outputs and produces the two control values that steer whatever produced them.



```C++
front end (Ddc / Ddcr)                    dp_mpsk_rx_loops_t
─────────────────────                     ───────────────
LO mix ─ cascade ─ matched filter ──y──>  carrier disc ──> freq_ctrl ─┐
   ^                    ^                 timing TED  ──> rate_ctrl ─┤
   └────────────────────┴──────────────────────────────────────────── ┘
```



That split is the whole reason two receiver types cost barely more than one. MpskReceiver drives a `Ddc` (complex input) and MpskReceiverR drives a `Ddcr` (real input, halfband R2C front end); both call the same [**dp\_mpsk\_rx\_take\_output()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_take_output) on every output their front end emits, so the loops are one implementation rather than two peers that can drift apart. The timing half is literally RateSync's — [**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md), embedded here — so a fix to the TED or its normaliser reaches RateSync and both receivers at once.


### One discriminator, on the symbol strobe



The carrier loop runs the M-th-power NDA error ([**dp\_carrier\_nda\_disc**](carrier__nda__core_8h.md#function-dp_carrier_nda_disc)) on the on-time strobe, from the first symbol to the last. Only that sample is a constellation point — the other terminal outputs fall between symbols, where the matched filter is averaging two of them, so their M-th power carries ISI rather than carrier phase.


This costs less than it appears to. The strobe fires every `m_out`-th output whatever the timing loop currently believes, so the NDA loop still pulls in before timing lock — it just does so on one consistent phase of the pulse instead of all of them.


There is no second, decision-directed discriminator to hand over to. One sat behind an opt-in flag until doppler#877, and measurement is why it is gone: across the ten paired cells where it engaged at all it moved 99% of the recovered symbols — by up to 0.37 on a unit-radius constellation — while changing the symbol error rate by a mean factor of 0.9999, t = 0.28. That is scatter, not a gain. A live branch that buys nothing measurable can only be a source of divergence between two receivers that should agree, so NDA is what this receiver does rather than what it does first (docs/design/mpsk.md §3.3).



### Units



`bn_carrier` and the timing loop's `bn` are both normalised to the **symbol rate**, so one setting means the same thing at every input rate — the same argument RateSync makes for referencing its control to the terminal stage. The discriminators produce a phase error in radians; `freq_ctrl` must be cycles per sample **at the LO's own rate**, which is the input rate for a complex front end and half it for a real one (the halfband decimates before the LO). Each receiver reports its own `lo_sps` for that reason, and the conversion lives in `freq_scale`. 



    
## Public Types Documentation




### enum mpsk\_\_rx\_\_loops\_8h\_1a61dadd085c1777f559549e05962b2c9e 

_Matched-filter pulse shape. Aliases of the cascade's own vocabulary so one set of names covers the whole family._ 
```C++
enum mpsk__rx__loops_8h_1a61dadd085c1777f559549e05962b2c9e {
    DP_MPSK_RX_PULSE_IANDD = DP_RC_PULSE_IANDD,
    DP_MPSK_RX_PULSE_RRC = DP_RC_PULSE_RRC
};
```




<hr>
## Public Functions Documentation




### function dp\_mpsk\_rx\_agc\_bn 

_Front-end AGC loop bandwidth:_ `ratio` _times the slower loop._
```C++
JM_FORCEINLINE double dp_mpsk_rx_agc_bn (
    double bn_carrier,
    double bn_timing,
    double ratio
) 
```



The one place the AGC bandwidth is computed. It is sized against the slower loop because the AGC sits inside both. A loop with a bandwidth of 0 is off and is left out. With both off there is nothing to be slower than and the answer is 0, which the cascade's enable\_agc declines, leaving the receiver un-levelled.




**Parameters:**


* `bn_carrier` Carrier loop noise bandwidth, normalized to the symbol rate; 0 for off. 
* `bn_timing` Timing loop noise bandwidth, normalized to the symbol rate; 0 for off. 
* `ratio` `bn_agc_ratio`, in (0, 1). 



**Returns:**

`ratio` times the smaller of the bandwidths that are not 0, in their units; 0 when both are 0. 





        

<hr>



### function dp\_mpsk\_rx\_config\_carrier 

_Size the carrier loop filter for its update rate._ 
```C++
void dp_mpsk_rx_config_carrier (
    dp_mpsk_rx_loops_t * l
) 
```



Called once, by [**dp\_mpsk\_rx\_loops\_init()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_loops_init). Designs the loop filter from `bn_carrier` (normalized to the symbol rate) and `zeta` at [**dp\_mpsk\_rx\_updates\_per\_symbol()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_updates_per_symbol) updates per symbol, and sets `freq_scale`, which turns the filter's phase command into cycles per LO sample.




**Parameters:**


* `l` Loops whose `bn_carrier`, `zeta` and `lo_sps` are already set. Must be non-NULL. 




        

<hr>



### function dp\_mpsk\_rx\_derive\_m\_out 

_Terminal outputs per symbol, derived: the largest even count in 2..8 the caller's own rate constraint allows._ 
```C++
JM_FORCEINLINE size_t dp_mpsk_rx_derive_m_out (
    double cap,
    int strict
) 
```



Even by construction (the Gardner detector needs an on-time strobe and a transition gate `m_out/2` back), capped at 8 because that is where an I&D matched filter reaches the coherent bound — past it the extra outputs buy nothing. The floor matters more than the cap: at low oversampling the shipped constant 8 is simply not available, and `m_out = 2` with `pulse="iandd"` degenerates the matched filter to a two-tap sum that barely opens the eye (measured lock statistic −0.34, acquisition failing about half the time). Deriving it is what stops a caller pairing a rate and an `m_out` that cannot work together.


**It is parameterised by the CONSTRAINT, not by the rate**, because the two twins do not share one. The complex path requires `sps >= m_out`; the real path requires `sps > 2*m_out`, strictly, because Ddcr needs a decimation ratio below 0.5. design/mpsk.md §8 states the real rule as `min(8, 2*floor(sps/4))` and that rule contradicts the constructor it feeds: at `sps = 8` it yields 4 (needs `8 > 8`) and at `sps = 16` it yields 8 (needs `16 > 16`) — both REJECTED by `dp_mpsk_receiver_create_real()`. A derivation whose answer cannot be built is worse than a default, so the bound is passed in and honoured here.




**Parameters:**


* `cap` Upper bound on `m_out` from the caller's constraint: `sps` for the complex twin, `sps/2` for the real one. 
* `strict` Non-zero when the bound is strict (`m_out < cap`) rather than inclusive (`m_out <= cap`) — the real twin's case. 



**Returns:**

An even count in 2..8, or 0 when the bound cannot carry even 2 — a refusal, not a clamp, because a receiver that cannot hand the detector two outputs per symbol has nothing to detect with. 





        

<hr>



### function dp\_mpsk\_rx\_disc 

_Run the NDA discriminator on one on-time strobe._ 
```C++
JM_FORCEINLINE  JM_HOT void dp_mpsk_rx_disc (
    dp_mpsk_rx_loops_t * l,
    float _Complex z
) 
```



Computes the M-th-power phase error and lock statistic, updates the lock EMA and its indicator, and steers the carrier loop. There is no AGC here: the discriminator divides out `|z|^M`, so it is amplitude-blind.


The discriminator, its lock EMA and the steer all run on every sample it is handed, from the first strobe to the last. Nothing gates them: `lock` is an indicator the caller reads, not an input the loop obeys.




**Parameters:**


* `l` Loops. 
* `z` The on-time strobe. 




        

<hr>



### function dp\_mpsk\_rx\_fold 

_Fold one front end's burst of outputs into both loops._ 
```C++
JM_FORCEINLINE  JM_HOT int dp_mpsk_rx_fold (
    dp_mpsk_rx_loops_t * l,
    const float _Complex * ys,
    size_t n,
    float _Complex * y_out,
    int ted,
    const double * pos,
    double * pos_out
) 
```



The whole per-sample body below the front end, and the reason the receiver is one object with two `step` entry points rather than two types: a complex DDC and a real DDCR differ in what they hand over, and in nothing they hand it to. Both entry points reduce to this call, so "the loops
behave identically regardless of front end" is a property of one function rather than a claim about two copies of one.




**Parameters:**


* `l` Loops. Must be non-NULL. 
* `ys` The terminal-stage outputs the front end just produced. 
* `n` How many. 
* `y_out` Receives the recovered symbol when the return is 1. 
* `ted` A DP\_RATESYNC\_TED\_\* detector — pass a literal for a specialised (branch-free) instantiation. 
* `pos` NULL, or each output's place, parallel to `ys` (the strobe-time probe's, doppler#3177). Pass NULL as a literal and the bookkeeping folds away. 
* `pos_out` With `pos:` receives the emitted symbol's `pos[oi]`. 



**Returns:**

1 if a symbol was emitted (into `y_out`), 0 otherwise. 





        

<hr>



### function dp\_mpsk\_rx\_freq\_est 

_Tracked carrier offset in cycles/sample at the LO's rate — the loop's own estimate, excluding the front end's configured centre._ 
```C++
double dp_mpsk_rx_freq_est (
    const dp_mpsk_rx_loops_t * l
) 
```



The carrier loop filter's integrator scaled by `freq_scale`; the proportional term is excluded. Positive means the carrier sits above the centre the LO is tuned to. 0.0 after init and reset. 

**Parameters:**


* `l` Loops. Must be non-NULL. 



**Returns:**

Tracked offset, cycles/sample at the LO's rate. 





        

<hr>



### function dp\_mpsk\_rx\_lock\_reset 

_Start the carrier lock again: no statistic, no block, unlocked._ 
```C++
void dp_mpsk_rx_lock_reset (
    dp_mpsk_rx_loops_t * l
) 
```





**Parameters:**


* `l` Must be non-NULL. 




        

<hr>



### function dp\_mpsk\_rx\_loops\_get\_state 

_Serialize the loops' mutable state into_ `blob` _._
```C++
void dp_mpsk_rx_loops_get_state (
    const dp_mpsk_rx_loops_t * l,
    void * blob
) 
```





**Parameters:**


* `l` Loops. Must be non-NULL. 
* `blob` Destination, at least [**dp\_mpsk\_rx\_loops\_state\_bytes()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_loops_state_bytes) bytes, caller-owned. 




        

<hr>



### function dp\_mpsk\_rx\_loops\_init 

_Initialise the loops in place (no allocation)._ 
```C++
void dp_mpsk_rx_loops_init (
    dp_mpsk_rx_loops_t * l,
    int m,
    double sps,
    double lo_sps,
    size_t m_out,
    double bn_carrier,
    double zeta,
    double bn_timing,
    double bn_agc_ratio,
    int ted,
    double lock_thresh,
    int differential
) 
```





**Parameters:**


* `l` Loops to initialise. Must be non-NULL. 
* `m` Constellation order M (2, 4, 8). 
* `sps` Samples per symbol at the receiver's input. 
* `lo_sps` Samples per symbol at the LO's own rate: `sps` for a complex front end, `sps/2` for a real one, whose halfband decimates before the LO. 
* `m_out` Terminal outputs per symbol (even, &gt;= 2). 
* `bn_carrier` Carrier loop noise bandwidth, per symbol. 
* `zeta` Damping factor for both loops. 
* `bn_timing` Timing loop noise bandwidth, per symbol. 
* `ted` A DP\_RATESYNC\_TED\_\* detector. 
* `lock_thresh` Declare threshold for the carrier lock indicator, on the lock EMA; the drop threshold sits at DP\_MPSK\_RX\_LOCK\_DOWN x it, and both directions are verify-counted. The EMA's H0 sd is DP\_CARRIER\_NDA\_LOCK\_NORM\_SD (0.1132) for every M, so this divided by that is the threshold in noise sigmas and its per-look Pfa is Q(that) — 0.5 is 4.42 sigma, Pfa 5e-6. See [**carrier\_nda\_core.h**](carrier__nda__core_8h.md). 
* `differential` bits(): differential (rotation-invariant) demap. 
* `bn_agc_ratio` Scales the front end's AGC off the SLOWEST of the loops that are on; must be in (0, 1). See [**dp\_mpsk\_rx\_agc\_bn()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_agc_bn). 




        

<hr>



### function dp\_mpsk\_rx\_loops\_reset 

_Re-seed both loops to their post-init state; keep configuration._ 
```C++
void dp_mpsk_rx_loops_reset (
    dp_mpsk_rx_loops_t * l
) 
```





**Parameters:**


* `l` Must be non-NULL. 




        

<hr>



### function dp\_mpsk\_rx\_loops\_set\_state 

_Restore the loops' mutable state from_ `blob` _._
```C++
int dp_mpsk_rx_loops_set_state (
    dp_mpsk_rx_loops_t * l,
    const void * blob
) 
```



Validates the outer envelope, restores the timing-loop child, then the carrier loop-filter child, and only then commits the loops' own scalars. 

**Parameters:**


* `l` Loops. Must be non-NULL. 
* `blob` Source blob from [**dp\_mpsk\_rx\_loops\_get\_state()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_loops_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID if any envelope rejects. A rejection by the carrier loop-filter child leaves the timing loop already restored. 





        

<hr>



### function dp\_mpsk\_rx\_loops\_state\_bytes 

_Bytes_ [_**dp\_mpsk\_rx\_loops\_get\_state()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_loops_get_state) _writes._
```C++
size_t dp_mpsk_rx_loops_state_bytes (
    const dp_mpsk_rx_loops_t * l
) 
```





**Parameters:**


* `l` Loops. Must be non-NULL. 



**Returns:**

Envelope + running scalars + timing-loop child + carrier loop-filter child, in bytes. 





        

<hr>



### function dp\_mpsk\_rx\_m\_out\_ok 

_Is_ `m_out` _a terminal-output count a chain bounded by_`cap` _can be built with? The validity rule_[_**dp\_mpsk\_rx\_derive\_m\_out()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_derive_m_out) _derives inside, ONE home for both._
```C++
JM_FORCEINLINE int dp_mpsk_rx_m_out_ok (
    double cap,
    size_t m_out,
    int strict
) 
```



Inside [**dp\_ratesync\_m\_ok()**](ratesync__core_8h.md#function-dp_ratesync_m_ok) (even, 2..8) and within the caller's rate bound, inclusive or strict exactly as [**dp\_mpsk\_rx\_derive\_m\_out()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_derive_m_out) reads it, so every count the derivation returns passes and a count it could not have returned for a larger `cap` still passes when it fits. It is NOT a divisibility rule: `m_out` need not divide `sps`. MpskReceiver's create asks it, and so do both DSSS receivers' configure\_chain\_raw(), so a receiver's own derived `n` is always one its configure accepts (#2650; the divisor check they carried was a survivor of the retired NDA-arm `n`).




**Parameters:**


* `cap` Upper bound from the caller's constraint: `sps` for the complex twin, `sps/2` for the real one. 
* `m_out` Candidate terminal outputs per symbol. 
* `strict` Non-zero when the bound is strict (`m_out < cap`), the real twin's case. 



**Returns:**

1 when `m_out` is valid, else 0 (a NaN `cap` is refused). 





        

<hr>



### function dp\_mpsk\_rx\_set\_freq\_est 

_Overwrite the tracked carrier offset (cycles/sample at the LO's rate) so the next output de-rotates by exactly_ `val` _._
```C++
void dp_mpsk_rx_set_freq_est (
    dp_mpsk_rx_loops_t * l,
    double val
) 
```



Rewrites the loop filter's integrator to `val / freq_scale` (0 when `freq_scale` is not positive) and the applied command to `-val`. 

**Parameters:**


* `l` Loops. Must be non-NULL. 
* `val` New offset, cycles/sample at the LO's rate. 




        

<hr>



### function dp\_mpsk\_rx\_set\_telemetry 

_Attach (or detach) telemetry across both loops; see_ [_**dp\_mpsk\_receiver\_set\_telemetry()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_telemetry) _, which forwards here._
```C++
int dp_mpsk_rx_set_telemetry (
    dp_mpsk_rx_loops_t * l,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim
) 
```



Registers seven probes under `prefix` and the timing loop's under "&lt;prefix&gt;.sync". Every name is built before anything registers. 

**Parameters:**


* `l` Loops. Must be non-NULL. 
* `tlm` Telemetry context (borrowed; must outlive the attachment), or NULL to detach both loops. 
* `prefix` Probe-name prefix; NULL means "rx". 
* `decim` Emit every decim-th symbol; &gt;= 1. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when a name is too long or the probe table is full (nothing is left attached). 





        

<hr>



### function dp\_mpsk\_rx\_set\_telemetry\_on 

[_**dp\_mpsk\_rx\_set\_telemetry()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_set_telemetry) _on an enable of the owner's; see_[_**dp\_mpsk\_receiver\_set\_telemetry\_on()**_](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_set_telemetry_on) _, which forwards here._
```C++
int dp_mpsk_rx_set_telemetry_on (
    dp_mpsk_rx_loops_t * l,
    dp_tlm_t * tlm,
    const char * prefix,
    uint32_t decim,
    int enable
) 
```





**Parameters:**


* `l` As there. 
* `tlm` As there. 
* `prefix` As there. 
* `decim` As there. 
* `enable` The owner's enable, 0 for the block's, or DP\_TLM\_OWN. 



**Returns:**

As there. 





        

<hr>



### function dp\_mpsk\_rx\_steer 

_Filter a carrier phase error and update_ `freq_ctrl` _._
```C++
JM_FORCEINLINE  JM_HOT void dp_mpsk_rx_steer (
    dp_mpsk_rx_loops_t * l,
    double pe
) 
```



**The negation is load-bearing.** A DDC mixes with its LO directly (`x * dp_lo_step_ctrl(...)`), where carrier\_nda's older loop mixed with the conjugate (`x * conjf(dp_lo_step_ctrl(...))`), so the same physical de-rotation is the opposite sign on this port. Without it the loop is positive feedback and the M-th-power S-curve's stable and unstable equilibria swap: the receiver locks _hard_ onto the half-way grid, timing and symbol count look perfect, and the only tell is the carrier lock metric sitting at a steady **negative** value (-0.48 for QPSK, where +0.62 is a real lock) while every symbol lands on a decision boundary.




**Parameters:**


* `l` Loops. Must be non-NULL. Writes `car_error` and `freq_ctrl`. 
* `pe` Carrier phase error from the discriminator, radians. 




        

<hr>



### function dp\_mpsk\_rx\_symbol\_to\_bits 

_Slice one recovered symbol to its log2(M) hard bits (LSB-first)._ 
```C++
int dp_mpsk_rx_symbol_to_bits (
    dp_mpsk_rx_loops_t * l,
    float _Complex y,
    uint8_t * bits
) 
```



Coherent mode emits the slicer's Gray label. Differential mode emits the Gray code of the index difference from the previous symbol (the first symbol after reset is differenced against index 0) and updates `prev_idx`. 

**Parameters:**


* `l` Loops. Must be non-NULL; `prev_idx` is updated in differential mode. 
* `y` Recovered (rotated) symbol, as emitted by [**dp\_mpsk\_rx\_take\_output()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_take_output). 
* `bits` Receives log2(M) bytes, each 0 or 1, LSB first; room for 3 is always enough. 



**Returns:**

The bit count written to `bits:` 1, 2 or 3. 





        

<hr>



### function dp\_mpsk\_rx\_take\_output 

_Fold one terminal-stage output into both loops._ 
```C++
JM_FORCEINLINE  JM_HOT int dp_mpsk_rx_take_output (
    dp_mpsk_rx_loops_t * l,
    float _Complex y,
    float _Complex * sym,
    int ted
) 
```



The receiver's whole per-output body, shared verbatim by the complex- and real-input types. On an on-time strobe it writes the recovered symbol and returns 1.




**Parameters:**


* `l` Loops. Must be non-NULL. 
* `y` One matched-filtered output from the front end. 
* `sym` Receives the recovered symbol when the return is 1. 
* `ted` A DP\_RATESYNC\_TED\_\* detector — pass a literal for a specialised (branch-free) instantiation. 



**Returns:**

1 if this output was an on-time strobe, 0 otherwise. 





        

<hr>



### function dp\_mpsk\_rx\_tlm\_cols 

_Name the columns_ [_**dp\_mpsk\_rx\_tlm\_row()**_](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_tlm_row) _left and convert them to the probes' units, in place._
```C++
void dp_mpsk_rx_tlm_cols (
    const dp_mpsk_rx_loops_t * l,
    int32_t * id,
    double * v,
    size_t stride,
    size_t n
) 
```





**Parameters:**


* `l` Must be non-NULL. 
* `id` Receives the probe id of each column. 
* `v` The first row's first column of these loops. 
* `stride` Values from one row to the next. 
* `n` Rows. 




        

<hr>



### function dp\_mpsk\_rx\_tlm\_flush 

_Report the symbol just recovered, both loops': a block of one event._ 
```C++
void dp_mpsk_rx_tlm_flush (
    const dp_mpsk_rx_loops_t * l,
    float _Complex y
) 
```



For a caller that steps the loops itself, once a symbol. On an enable of its own the event is on the first sample of the last [**dp\_tlm\_event\_take()**](dp__tlm__core_8h.md#function-dp_tlm_event_take). 

**Parameters:**


* `l` Must be non-NULL; detached, this does nothing. 
* `y` The symbol, emitted as "&lt;prefix&gt;.sym.i/.q". 




        

<hr>



### function dp\_mpsk\_rx\_tlm\_row 

_The telemetry row of the symbol just recovered, both loops'._ 
```C++
JM_FORCEINLINE void dp_mpsk_rx_tlm_row (
    const dp_mpsk_rx_loops_t * l,
    float _Complex y,
    double * v
) 
```



What a kernel leaves of a symbol: the fields as the loops hold them, a column for each probe in the order of [**dp\_mpsk\_rx\_tlm\_cols()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_tlm_cols), which names and converts them after the kernel. 

**Parameters:**


* `l` Must be non-NULL. 
* `y` The symbol, for "&lt;prefix&gt;.sym.i/.q". 
* `v` Receives [**DP\_MPSK\_RX\_TLM\_COLS**](mpsk__rx__loops_8h.md#define-dp_mpsk_rx_tlm_cols) values.



**Note:**

C only: the body calls crealf() and cimagf(), which C++ does not have ([**dp\_complex.h**](dp__complex_8h.md), "From C++"). C++ uses [**dp\_mpsk\_rx\_tlm\_flush()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_tlm_flush). 





        

<hr>



### function dp\_mpsk\_rx\_updates\_per\_symbol 

_How many times per symbol the carrier loop updates._ 
```C++
JM_FORCEINLINE double dp_mpsk_rx_updates_per_symbol (
    const dp_mpsk_rx_loops_t * l
) 
```



Always 1: the discriminator reads the on-time strobe, one output per symbol. It is the loop filter's update rate, which [**dp\_mpsk\_rx\_config\_carrier()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_config_carrier) sizes the filter against.




**Parameters:**


* `l` Loops (unused). 



**Returns:**

1.0 carrier-loop updates per symbol. 





        

<hr>
## Macro Definition Documentation





### define DP\_MPSK\_RX\_AGC\_ALPHA 

```C++
#define DP_MPSK_RX_AGC_ALPHA `0.01`
```



Power-detector EMA coefficient of the front-end AGC (dimensionless, per AGC update). 


        

<hr>



### define DP\_MPSK\_RX\_AGC\_BW\_RATIO 

```C++
#define DP_MPSK_RX_AGC_BW_RATIO `0.05`
```



Default AGC-to-slowest-loop bandwidth ratio (0.05, i.e. 20x slower); what `bn_agc_ratio = 0` derives to. 


        

<hr>



### define DP\_MPSK\_RX\_AGC\_RATIO\_DEFAULT 

_AGC bandwidth ratio, derived: 20x slower than the slowest loop it feeds. The RATIO is the part that is not negotiable (see the block above); the value is_ `DP_MPSK_RX_AGC_BW_RATIO` _, and it is a parameter only because the right separation depends on how fast the channel's LEVEL moves against its phase and timing. Zero asks for the default rather than being rejected._
```C++
#define DP_MPSK_RX_AGC_RATIO_DEFAULT `DP_MPSK_RX_AGC_BW_RATIO`
```




<hr>



### define DP\_MPSK\_RX\_LOCK\_DOWN 

```C++
#define DP_MPSK_RX_LOCK_DOWN `0.8`
```



Carrier lock drop threshold as a fraction of the declare threshold. 


        

<hr>



### define DP\_MPSK\_RX\_LOCK\_N\_DOWN 

```C++
#define DP_MPSK_RX_LOCK_N_DOWN `32u`
```



Consecutive below-drop-threshold symbols that withdraw carrier lock. 


        

<hr>



### define DP\_MPSK\_RX\_LOCK\_N\_UP 

```C++
#define DP_MPSK_RX_LOCK_N_UP `8u`
```



Consecutive above-threshold symbols that declare carrier lock. 


        

<hr>



### define DP\_MPSK\_RX\_LOCK\_THRESH\_DEFAULT 

_Lock threshold, derived:_ `sigma_H0 * eta(Pfa)` _at_`Pfa = 5e-6` _._
```C++
#define DP_MPSK_RX_LOCK_THRESH_DEFAULT `0.4999`
```



`0.1132 * 4.4159 = 0.4999`, which is the 0.5 that shipped — so this row changes no behaviour and is here because a number that was picked and a number that was derived look identical until one of them has to move. The limited statistic reads ~1.0 at lock for EVERY M (§4), so no per-M correction is carried.


### It is sized against H0 alone, and that bounds where it means anything



`sigma_H0 * eta(Pfa)` is a FALSE-ALARM threshold: it answers "how high must
the statistic be before noise alone rarely reaches it". The other half of a detector's sizing — how often the statistic clears it when the receiver IS locked — depends on Es/N0, and "reads ~1.0 at lock" carried no Es/N0 with it until this block. Measured over the scored window, at the geometry the standard battery uses (`docs/design/rx-test.md`; the duty cycles are in the standard record, `dp_rx_result_t::lock_duty`):



|Es/N0 (BPSK)   ||`locked` duty   |statistic &gt; 0    |
|-----|-----|-----|-----|
|6.79 dB   |SER = 1e-3   |**100 %**   |100 %    |
|+1 dB   ||69 %   |100 %    |
|0 dB   ||**24 %**   |100 %    |
|−3 dB   ||0.2 %   |95 %   |






At 0 dB the loops are tracking — the statistic is positive throughout, and a concatenated link over that same record delivers **error-free frames** (`docs/design/fec-receive.md` §8). What refuses is the threshold.


**So this default is an UNCODED-link indicator.** A caller running below its own SER = 1e-3 anchor — which is where forward error correction exists to put you — must not gate on `dp_mpsk_receiver_get_locked()`. Pass a threshold sized for the link, or gate on something that works there: frame synchronization, or the node-sync statistic (`dp_node_sync_score`), which in lock reads the channel symbol error rate directly.


doppler#835 carries the measurement and the options; nothing here has changed behaviour, because a threshold that moves silently is worse than one whose scope is written down. 



        

<hr>



### define DP\_MPSK\_RX\_LOOPS\_STATE\_MAGIC 

```C++
#define DP_MPSK_RX_LOOPS_STATE_MAGIC `DP_FOURCC ('M', 'R', 'X', 'L')`
```



State-blob envelope magic for the loops ("MRXL"). 


        

<hr>



### define DP\_MPSK\_RX\_LOOPS\_STATE\_VERSION 

```C++
#define DP_MPSK_RX_LOOPS_STATE_VERSION `10u /* v10: the timing loop's settle test (#4098); v9: the block lock (#4040); v8: LockDet's stated rates (#4046) */`
```



State-blob layout version for the loops. 


        

<hr>



### define DP\_MPSK\_RX\_M\_OUT\_DEFAULT 

```C++
#define DP_MPSK_RX_M_OUT_DEFAULT `8`
```



Terminal outputs per symbol a composing C caller uses by default: 8. 


        

<hr>



### define DP\_MPSK\_RX\_NUM\_PHASES 

```C++
#define DP_MPSK_RX_NUM_PHASES `1024u`
```



Bank arms the composed C callers (async DSSS receiver, tests, validation harnesses) pass explicitly: 1024. 


        

<hr>



### define DP\_MPSK\_RX\_NUM\_PHASES\_DEFAULT 

_Matched-filter bank arms, derived: the measured saturation point._ 
```C++
#define DP_MPSK_RX_NUM_PHASES_DEFAULT `64u`
```



64 against a shipped 1024 — a 16x bank for no measurable gain. The arms set the fractional-timing resolution to 1/N of an output period, and the measurement (design/mpsk.md §8) finds it saturating at 64 on RRC and inert at every value on I&D. 


        

<hr>



### define DP\_MPSK\_RX\_TLM\_COLS 

```C++
#define DP_MPSK_RX_TLM_COLS `(7 + DP_RATESYNC_TLM_COLS + 4)`
```



Probes of both loops: the columns of a symbol's row, this loop set's seven, then the timing loop's, then a composer's four. 


        

<hr>



### define DP\_MPSK\_RX\_ZETA\_DEFAULT 

_Loop damping, derived:_ `1/sqrt(2)` _, underdamped (1.0 is critical)._
```C++
#define DP_MPSK_RX_ZETA_DEFAULT `0.70710678118654752`
```



A constant, not a computation — nothing in this receiver moves the optimal damping, and both loops already share one value. It is a parameter only because it was once thought to be one. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_rx_loops.h`

