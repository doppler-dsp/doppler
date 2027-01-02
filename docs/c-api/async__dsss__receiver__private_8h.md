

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
|  [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* | [**dp\_\_async\_dsss\_receiver\_create\_cold**](#function-dp__async_dsss_receiver_create_cold) (const uint8\_t \* code, size\_t code\_len, double chip\_rate, double symbol\_rate, double sample\_rate, int m, double cn0\_dbhz, double pfa, double pd, double doppler\_uncertainty, size\_t segments, size\_t sps, int differential, double refine\_max\_error\_db, size\_t refine\_samples\_per\_symbol, double refine\_design\_margin\_db, size\_t refine\_n\_fft, size\_t refine\_zero\_pad, bool refine\_sequential, size\_t refine\_max\_n\_blocks, double carrier\_freq\_hz, double fade\_hold\_s, bool reacquire, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* frame, double doppler\_rate, bool refine, int max\_errors, size\_t target\_errors, double conf, const char \*\* why) <br>[_**dp\_async\_dsss\_receiver\_create()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create) _without its last step, the one use of the search's memory: for a receiver that will not search._ |
|  int | [**dp\_\_async\_dsss\_receiver\_dwell\_ends\_in**](#function-dp__async_dsss_receiver_dwell_ends_in) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, size\_t x\_len) <br>_Would a call of_ `x_len` _samples end a dwell of the receiver's search? The pool runs its search before the receivers in that call, and beside them in every other._ |
|  void | [**dp\_\_async\_dsss\_receiver\_end\_after**](#function-dp__async_dsss_receiver_end_after) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len) <br>[_**dp\_async\_dsss\_receiver\_end()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_end) _, with the last samples of the input still to come and the frame rows kept._ |
|  size\_t | [**dp\_\_async\_dsss\_receiver\_events\_max**](#function-dp__async_dsss_receiver_events_max) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, size\_t x\_len, size\_t calls) <br>_The most events any one enable of a pooled receiver can have in_ `x_len` _samples, however they are cut into calls._ |
|  void | [**dp\_\_async\_dsss\_receiver\_gather\_frames**](#function-dp__async_dsss_receiver_gather_frames) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state) <br>_Drop the frame rows gathered so far, and from now on keep those of every steps() until the next call of this one._  |
|  const double \* | [**dp\_\_async\_dsss\_receiver\_get\_strobes**](#function-dp__async_dsss_receiver_get_strobes) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, size\_t \* n) <br>_Where the symbols of the last steps() call sit on the input, one for each symbol it demodulated, in order._  |
|  bool | [**dp\_\_async\_dsss\_receiver\_is\_sidelobe**](#function-dp__async_dsss_receiver_is_sidelobe) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, const [**dp\_correlator\_hit\_t**](structdp__correlator__hit__t.md) \* cand, const [**dp\_correlator\_hit\_t**](structdp__correlator__hit__t.md) \*const \* em, const double \* stat, size\_t n, double gate) <br>_Is a peak no more than the sidelobes of the stronger ones: the pick's second rule (doppler#2554), exported for its test._  |
|  const [**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* | [**dp\_\_async\_dsss\_receiver\_reader**](#function-dp__async_dsss_receiver_reader) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state) <br>_The receiver's own frame reader, for a live view to list its frames._  |
|  int | [**dp\_\_async\_dsss\_receiver\_refine\_decided**](#function-dp__async_dsss_receiver_refine_decided) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state) <br>_Whether the refine has decided: its carrier estimator is ready (and, with the fine hand-over on, the fine dwell is in), or it has given up at its block cap. The one predicate the receiver's own steps() and its period loop ask, exported for a test that stops a stream at that point (a checkpoint taken there) rather than keep a copy that drifts. No caller is promised it._  |
|  void | [**dp\_\_async\_dsss\_receiver\_release**](#function-dp__async_dsss_receiver_release) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state) <br>[_**dp\_async\_dsss\_receiver\_reset()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_reset) _, with the frames kept: the rows not yet dropped and the counts. A frame under way counts as bad._ |
|  int | [**dp\_\_async\_dsss\_receiver\_set\_frame**](#function-dp__async_dsss_receiver_set_frame) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* frame, int max\_errors, size\_t target\_errors, double conf, const char \*\* why) <br>_Say which frame the signal carries, for the receiver to read._  |
|  int | [**dp\_async\_dsss\_receiver\_set\_pooled**](#function-dp_async_dsss_receiver_set_pooled) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, bool on) <br>_Make a receiver a pooled one: while it holds nothing it is idle (DP\_ASYNC\_DSSS\_RX\_IDLE), consuming samples without searching, until a controller seeds it (docs/design/async-dsss-receiver.md §6)._  |
|  int | [**dp\_async\_dsss\_receiver\_set\_search\_only**](#function-dp_async_dsss_receiver_set_search_only) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, size\_t n\_picks) <br>_Make a receiver a controller's search: each dwell's pick runs for ranks 0 …_ `n_picks` _- 1 and the survivors are kept for take\_picks(), and the receiver never seeds itself._ |
|  size\_t | [**dp\_async\_dsss\_receiver\_take\_picks**](#function-dp_async_dsss_receiver_take_picks) ([**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* state, double \* chip\_phase, double \* doppler\_hz, double \* cn0\_dbhz, size\_t max) <br>_Take a search-only receiver's waiting picks, in the order their dwells found them (each dwell's strongest first), and clear them._  |




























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
    double fade_hold_s,
    bool reacquire,
    const dp_wfm_frame_desc_t * frame,
    double doppler_rate,
    bool refine,
    int max_errors,
    size_t target_errors,
    double conf,
    const char ** why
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
* `fade_hold_s` The release rule. 
* `frame` What a frame looks like; NULL for none. 
* `doppler_rate` The Doppler rate bound, Hz/s. 
* `refine` Refine before tracking. 
* `max_errors` The frame reader's; -1, 0 and 0 leave them alone. 
* `why` Set to the refusal's sentence where there is one; may be NULL. 



**Returns:**

The receiver, or NULL where [**dp\_async\_dsss\_receiver\_create()**](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_create) refuses. 





        

<hr>



### function dp\_\_async\_dsss\_receiver\_dwell\_ends\_in 

_Would a call of_ `x_len` _samples end a dwell of the receiver's search? The pool runs its search before the receivers in that call, and beside them in every other._
```C++
int dp__async_dsss_receiver_dwell_ends_in (
    const dp_async_dsss_receiver_state_t * state,
    size_t x_len
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Input samples the call would be given. 



**Returns:**

1 or 0; 0 when the receiver is not searching. 





        

<hr>



### function dp\_\_async\_dsss\_receiver\_end\_after 

[_**dp\_async\_dsss\_receiver\_end()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_end) _, with the last samples of the input still to come and the frame rows kept._
```C++
void dp__async_dsss_receiver_end_after (
    dp_async_dsss_receiver_state_t * state,
    const float _Complex * x,
    size_t x_len
) 
```



For the pool, which holds back samples until it has a group of them. Their symbols go to nobody but the frames, and no telemetry record is written.




**Parameters:**


* `state` Must be non-NULL. 
* `x` The last input samples; may be NULL when `x_len` is 0. 
* `x_len` How many. 




        

<hr>



### function dp\_\_async\_dsss\_receiver\_events\_max 

_The most events any one enable of a pooled receiver can have in_ `x_len` _samples, however they are cut into calls._
```C++
size_t dp__async_dsss_receiver_events_max (
    const dp_async_dsss_receiver_state_t * state,
    size_t x_len,
    size_t calls
) 
```



Nothing in the receiver runs faster than the partial sums its code loop closes, or the samples the rate converter makes of them where those are more. A hand-over adds what it reads again of the samples kept for it, and the closes and the output of the fresh loop; a pool seeds a receiver only between two groups, so there is one. Every call may add one event more, a change of state.




**Parameters:**


* `state` Must be non-NULL. 
* `x_len` Samples. 
* `calls` Calls they come in. 



**Returns:**

Events, or SIZE\_MAX where that does not fit. 





        

<hr>



### function dp\_\_async\_dsss\_receiver\_gather\_frames 

_Drop the frame rows gathered so far, and from now on keep those of every steps() until the next call of this one._ 
```C++
void dp__async_dsss_receiver_gather_frames (
    dp_async_dsss_receiver_state_t * state
) 
```



The pool steps a receiver many times in one push, and gives out the frames of the whole push.




**Parameters:**


* `state` Must be non-NULL. With no frame this does nothing. 




        

<hr>



### function dp\_\_async\_dsss\_receiver\_get\_strobes 

_Where the symbols of the last steps() call sit on the input, one for each symbol it demodulated, in order._ 
```C++
const double * dp__async_dsss_receiver_get_strobes (
    const dp_async_dsss_receiver_state_t * state,
    size_t * n
) 
```



A record's sample is the partial a symbol came out on, a quarter of a code period wide, and later than the symbol by the filters' delay. This is the strobe itself on the receiver's input, a fraction of a sample, with the delays taken out: the demodulator's place for it, carried back through the rate converter and through the code loop's own wraps.


It runs with telemetry attached or without and changes no symbol. What it counts is in the state blob, so a receiver a set\_state() restored goes on placing its symbols where the saved one would have.




**Parameters:**


* `state` Must be non-NULL. 
* `n` Receives how many. 



**Returns:**

Input samples from that call's first one, fractional and below 0 for a symbol sent before it; NaN where it cannot be placed. Valid until the next call; may be NULL when `n` is 0. 





        

<hr>



### function dp\_\_async\_dsss\_receiver\_is\_sidelobe 

_Is a peak no more than the sidelobes of the stronger ones: the pick's second rule (doppler#2554), exported for its test._ 
```C++
bool dp__async_dsss_receiver_is_sidelobe (
    const dp_async_dsss_receiver_state_t * state,
    const dp_correlator_hit_t * cand,
    const dp_correlator_hit_t *const * em,
    const double * stat,
    size_t n,
    double gate
) 
```



True when the statistic of `cand` exceeds what the emitters' sidelobes can read at its cell by no more than `gate`. It reads as few of their exact ratios as the verdict takes, and the verdict is the one all of them give.




**Parameters:**


* `state` Must be non-NULL. 
* `cand` The peak. 
* `em` The emitters found so far, `n` of them. 
* `stat` Each one's statistic on its own lag. 
* `n` At most DP\_ASYNC\_DSSS\_RX\_MAX\_PEAKS; 0 leaves the gate alone. 
* `gate` The search's gate, as a statistic. 



**Returns:**

true when the peak is to be dropped as a sidelobe. 





        

<hr>



### function dp\_\_async\_dsss\_receiver\_reader 

_The receiver's own frame reader, for a live view to list its frames._ 
```C++
const dp_frame_reader_state_t * dp__async_dsss_receiver_reader (
    const dp_async_dsss_receiver_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

It, or NULL when the receiver was built with no frame. 





        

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



### function dp\_\_async\_dsss\_receiver\_release 

[_**dp\_async\_dsss\_receiver\_reset()**_](async__dsss__receiver__core_8h.md#function-dp_async_dsss_receiver_reset) _, with the frames kept: the rows not yet dropped and the counts. A frame under way counts as bad._
```C++
void dp__async_dsss_receiver_release (
    dp_async_dsss_receiver_state_t * state
) 
```



For the pool, which lets go of a receiver's signal while the stream, and the counts over it, go on.




**Parameters:**


* `state` Must be non-NULL. 




        

<hr>



### function dp\_\_async\_dsss\_receiver\_set\_frame 

_Say which frame the signal carries, for the receiver to read._ 
```C++
int dp__async_dsss_receiver_set_frame (
    dp_async_dsss_receiver_state_t * state,
    const dp_wfm_frame_desc_t * frame,
    int max_errors,
    size_t target_errors,
    double conf,
    const char ** why
) 
```



For the creates, before the first sample: it replaces the reader and its counts.




**Parameters:**


* `state` Must be non-NULL. 
* `frame` The description; copied. NULL reads no frames. 
* `max_errors` [**dp\_frame\_reader\_create()**](frame__reader__core_8h.md#function-dp_frame_reader_create)'s. 
* `target_errors` [**dp\_frame\_reader\_create()**](frame__reader__core_8h.md#function-dp_frame_reader_create)'s. 
* `conf` [**dp\_frame\_reader\_create()**](frame__reader__core_8h.md#function-dp_frame_reader_create)'s. 
* `why` On refusal, receives a static sentence; may be NULL. 



**Returns:**

`DP_OK`, or `DP_ERR_INVALID` with `why` set and nothing changed: a last stage that is a convolutional code, or what [**dp\_frame\_reader\_create()**](frame__reader__core_8h.md#function-dp_frame_reader_create) refuses. 





        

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

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/async_dsss_receiver/async_dsss_receiver_private.h`

