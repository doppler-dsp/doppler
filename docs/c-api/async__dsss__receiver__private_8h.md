

# File async\_dsss\_receiver\_private.h



[**FileList**](files.md) **>** [**async\_dsss\_receiver**](dir_565c73e0c8995e904663dd9fb6485ceb.md) **>** [**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md)

[Go to the source code of this file](async__dsss__receiver__private_8h_source.md)

_A receiver's roles inside an AsyncDsssPool: pooled (idle until seeded) and search-only (the controller's one search)._ [More...](#detailed-description)

* `#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"`
* `#include "doppler/correlator/correlator_core.h"`
* `#include <math.h>`
* `#include <stdbool.h>`
* `#include <stddef.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* | [**dp\_\_async\_dsss\_receiver\_create\_cold**](#function-dp__async_dsss_receiver_create_cold) (const uint8\_t \* code, size\_t code\_len, double chip\_rate, double symbol\_rate, double sample\_rate, int m, double cn0\_dbhz, double pfa, double pd, double doppler\_uncertainty, size\_t segments, size\_t sps, int differential, double refine\_max\_error\_db, size\_t refine\_samples\_per\_symbol, double refine\_design\_margin\_db, size\_t refine\_n\_fft, size\_t refine\_zero\_pad, bool refine\_sequential, size\_t refine\_max\_n\_blocks, double carrier\_freq\_hz, double lost\_confirm\_s, bool reacquire, double code\_only\_s, double doppler\_rate, bool refine) <br>[_**dp\_async\_dsss\_receiver\_create()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create) _without its last step, the one use of the search's memory: for a receiver that will not search._ |
|  int | [**dp\_\_async\_dsss\_receiver\_refine\_decided**](#function-dp__async_dsss_receiver_refine_decided) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state) <br>_Whether the refine has decided: its carrier estimator is ready (and, with the fine hand-over on, the fine dwell is in), or it has given up at its block cap. The one predicate the receiver's own steps() and its period loop ask, exported for a test that stops a stream at that point (a checkpoint taken there) rather than keep a copy that drifts. No caller is promised it._  |
|  int | [**dp\_async\_dsss\_receiver\_set\_pooled**](#function-dp_async_dsss_receiver_set_pooled) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, bool on) <br>_Make a receiver a pooled one: while it holds nothing it is idle (DP\_ASYNC\_DSSS\_RX\_IDLE), consuming samples without searching, until a controller seeds it (docs/design/async-dsss-receiver.md §6)._  |
|  int | [**dp\_async\_dsss\_receiver\_set\_search\_only**](#function-dp_async_dsss_receiver_set_search_only) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, size\_t n\_picks) <br>_Make a receiver a controller's search: each dwell's pick runs for ranks 0 …_ `n_picks` _- 1 and the survivors are kept for take\_picks(), and the receiver never seeds itself._ |
|  size\_t | [**dp\_async\_dsss\_receiver\_take\_picks**](#function-dp_async_dsss_receiver_take_picks) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, double \* chip\_phase, double \* doppler\_hz, double \* cn0\_dbhz, size\_t max) <br>_Take a search-only receiver's waiting picks, in the order their dwells found them (each dwell's strongest first), and clear them._  |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_\_async\_dsss\_receiver\_sym\_t\_off**](#function-dp__async_dsss_receiver_sym_t_off) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* s, int off) <br>_Silence the strobe-time probe ("&lt;prefix&gt;.sym.t") and stop its per-symbol work, keeping it registered: a test's control._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_ADR\_SETTLE\_JITTER**](async__dsss__receiver__private_8h.md#define-dp_adr_settle_jitter)  `0.29`<br> |
| define  | [**DP\_ADR\_SETTLE\_OPEN**](async__dsss__receiver__private_8h.md#define-dp_adr_settle_open)  `0.73`<br> |
| define  | [**DP\_ADR\_SETTLE\_SCATTER**](async__dsss__receiver__private_8h.md#define-dp_adr_settle_scatter)  `0.036`<br> |
| define  | [**DP\_ADR\_SETTLE\_SHIFT**](async__dsss__receiver__private_8h.md#define-dp_adr_settle_shift)  `0.32`<br> |

## Detailed Description


The pool's plumbing (docs/design/async-dsss-receiver.md §5, §6), kept out of [**async\_dsss\_receiver\_core.h**](async__dsss__receiver__core_8h.md) so the receiver's documented API does not carry them. They are still exported: this header sits under native/inc, so it is installed and its symbols are in cmake/public-symbols.txt, which is what lets the pool, a separate component, link to them. No caller is promised them; the pool is the one user, and it sets both at create. Both values still travel in the receiver's blob (v15)  a pooled receiver restores pooled and idle, a search restores its pick count  pinned by test\_async\_dsss\_receiver\_core's round trip. 


    
## Public Functions Documentation




### function dp\_\_async\_dsss\_receiver\_create\_cold 

[_**dp\_async\_dsss\_receiver\_create()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create) _without its last step, the one use of the search's memory: for a receiver that will not search._
```C++
dp_async_dsss_receiver_state_t * dp__async_dsss_receiver_create_cold (
    const uint8_t * code,
    size_t code_len,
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
    double lost_confirm_s,
    bool reacquire,
    double code_only_s,
    double doppler_rate,
    bool refine
) 
```



A pool's receivers idle until the controller seeds them, so their search's memory stays unused, and costs neither time at create nor resident memory (doppler#4048). The receiver is otherwise the same one, bit for bit; if it does search, its first dwell pays for the memory's first use.


Every parameter is [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create)'s of the same name.




**Parameters:**


* `code` The code and its length, chips. 
* `chip_rate` The rates, Hz. 
* `m` PSK order. 
* `cn0_dbhz` The design point. 
* `doppler_uncertainty` Half the searched span, Hz. 
* `segments` The tracking chain's grid. 
* `differential` Differential demap. 
* `refine_max_error_db` The refine's. 
* `refine_design_margin_db` The refine's. 
* `refine_sequential` The refine's. 
* `carrier_freq_hz` The carrier, Hz; 0 for none. 
* `lost_confirm_s` The release rule. 
* `code_only_s` The code-only window, s. 
* `doppler_rate` The Doppler rate bound, Hz/s. 
* `refine` Refine before tracking. 



**Returns:**

The receiver, or NULL where [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create) refuses. 





        

<hr>



### function dp\_\_async\_dsss\_receiver\_refine\_decided 

_Whether the refine has decided: its carrier estimator is ready (and, with the fine hand-over on, the fine dwell is in), or it has given up at its block cap. The one predicate the receiver's own steps() and its period loop ask, exported for a test that stops a stream at that point (a checkpoint taken there) rather than keep a copy that drifts. No caller is promised it._ 
```C++
int dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL, refining or not. 



**Returns:**

1 when decided, else 0. 





        

<hr>



### function dp\_async\_dsss\_receiver\_set\_pooled 

_Make a receiver a pooled one: while it holds nothing it is idle (DP\_ASYNC\_DSSS\_RX\_IDLE), consuming samples without searching, until a controller seeds it (docs/design/async-dsss-receiver.md §6)._ 
```C++
int dp_async_dsss_receiver_set_pooled (
    dp_async_dsss_receiver_state_t * state,
    bool on
) 
```



A pool's receivers do not search for themselves: the controller's one search finds the signals and seed() hands each to an idle receiver (§5). Pooled, reset() and a release with `reacquire` return the receiver to idle instead of to its own search, and seed() is taken while idle as while searching. Turning it on while searching goes idle at once; turning it off while idle restarts the search. A receiver that holds a signal keeps it either way.




**Parameters:**


* `state` Must be non-NULL. 
* `on` Pooled or not. 



**Returns:**

`DP_OK`. 





        

<hr>



### function dp\_async\_dsss\_receiver\_set\_search\_only 

_Make a receiver a controller's search: each dwell's pick runs for ranks 0 …_ `n_picks` _- 1 and the survivors are kept for take\_picks(), and the receiver never seeds itself._
```C++
int dp_async_dsss_receiver_set_search_only (
    dp_async_dsss_receiver_state_t * state,
    size_t n_picks
) 
```



The pool's one search (docs/design/async-dsss-receiver.md §5) is a receiver in this mode, fed the same samples as the pool's receivers. A dwell that decides inside a call runs the pick of §7.2 once per rank against the exclusions (set\_exclusions(), read at the call's first sample and carried forward with it), and each surviving peak is kept with its code phase carried to the sample after the call: the phase seed() wants on a receiver fed the same call. A peak outside the seed domain is counted in `refused_hits`, as a normal receiver counts it. Picks accumulate, up to DP\_ASYNC\_DSSS\_RX\_MAX\_PEAKS, until taken. 0 is a normal receiver again, its waiting picks dropped.




**Parameters:**


* `state` Must be non-NULL. 
* `n_picks` Ranks a dwell reports, at most DP\_ASYNC\_DSSS\_RX\_MAX\_PEAKS; 0 = off. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` (nothing changes) past the cap. 





        

<hr>



### function dp\_async\_dsss\_receiver\_take\_picks 

_Take a search-only receiver's waiting picks, in the order their dwells found them (each dwell's strongest first), and clear them._ 
```C++
size_t dp_async_dsss_receiver_take_picks (
    dp_async_dsss_receiver_state_t * state,
    double * chip_phase,
    double * doppler_hz,
    double * cn0_dbhz,
    size_t max
) 
```



A pick waits until taken. Taken calls after the one that found it, its phase is carried to the sample after the last one fed, dilated with a carrier, as a hit is carried to its hand-off; and a signal a later dwell picks again (within the exclusions' one chip) replaces its waiting pick with the fresher estimate, so the list holds each signal once.




**Parameters:**


* `state` Must be non-NULL. 
* `chip_phase` Out: each pick's code phase at the sample after the last one fed, chips; at least `max`. 
* `doppler_hz` Out: its Doppler estimate, Hz. 
* `cn0_dbhz` Out: its C/N0 estimate, dB-Hz. 
* `max` Capacity of each array. 



**Returns:**

The picks written, at most `max`; any past it are dropped. 





        

<hr>
## Public Static Functions Documentation




### function dp\_\_async\_dsss\_receiver\_sym\_t\_off 

_Silence the strobe-time probe ("&lt;prefix&gt;.sym.t") and stop its per-symbol work, keeping it registered: a test's control._ 
```C++
static inline void dp__async_dsss_receiver_sym_t_off (
    dp_async_dsss_receiver_state_t * s,
    int off
) 
```



With `off` set, the receiver runs the chain exactly as with no attachment of this probe  [**dp\_mpsk\_receiver\_steps()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_steps), not the at form  and emits no ".sym.t" record, while every other probe keeps its id. So a test compares the other records with the probe live and silent, record for record (test\_async\_dsss\_receiver\_core.c). Never set by a caller.




**Parameters:**


* `s` Must be non-NULL. 
* `off` 1 to silence, 0 to restore. 




        

<hr>
## Macro Definition Documentation





### define DP\_ADR\_SETTLE\_JITTER 

```C++
#define DP_ADR_SETTLE_JITTER `0.29`
```



The strobe's error squared is this times bn, where it decides a slip. 


        

<hr>



### define DP\_ADR\_SETTLE\_OPEN 

```C++
#define DP_ADR_SETTLE_OPEN `0.73`
```



Rate over bn times this is how far off the loop's rate already put it. 


        

<hr>



### define DP\_ADR\_SETTLE\_SCATTER 

```C++
#define DP_ADR_SETTLE_SCATTER `0.036`
```



The rms scatter about that. 


        

<hr>



### define DP\_ADR\_SETTLE\_SHIFT 

```C++
#define DP_ADR_SETTLE_SHIFT `0.32`
```



Rate over bn times this is how much nearer the slip point a rate brings. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/async_dsss_receiver/async_dsss_receiver_private.h`

