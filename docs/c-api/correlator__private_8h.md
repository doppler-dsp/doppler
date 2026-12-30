

# File correlator\_private.h



[**FileList**](files.md) **>** [**correlator**](dir_296d11a08af6c23b555f7cd87cd10cbd.md) **>** [**correlator\_private.h**](correlator__private_8h.md)

[Go to the source code of this file](correlator__private_8h_source.md)

_The correlator's detection layer: the ring, the noise estimate, the one peak picker and the framed push._ [More...](#detailed-description)

* `#include <math.h>`
* `#include <stdint.h>`
* `#include <stdlib.h>`
* `#include <string.h>`
* `#include "doppler/correlator/correlator_core.h"`
* `#include "doppler/f32_buffer/f32_buffer_core.h"`
* `#include "doppler/util/util_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_det\_peak\_pick\_t**](structdp__det__peak__pick__t.md) <br> |
| struct | [**dp\_search\_extra\_t**](structdp__search__extra__t.md) <br>_Per-object extra header for an engine's cross-call state._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef int(\* | [**dp\_det\_frame\_step\_fn**](#typedef-dp_det_frame_step_fn)  <br>_One frame's work for dp\_det\_framed\_push(): correlate_ `frame` _and, on a dump that passes the gate, write ONE result at index_`slot` _of_`result` _. Returns 1 if it wrote one, 0 if not_ _never more._ |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_\_correlator\_dwell\_fill\_at**](#function-dp__correlator_dwell_fill_at) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* state, double back) <br>[_**dp\_correlator\_dwell\_fill()**_](correlator__core_8h.md#function-dp_correlator_dwell_fill) _as it was_`back` _samples ago; 0 before the engine's first sample._ |
|  size\_t | [**dp\_\_search\_consumed**](#function-dp__search_consumed) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br>[_**dp\_correlator\_consumed()**_](correlator__core_8h.md#function-dp_correlator_consumed) _on a search flavor._ |
|  [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* | [**dp\_\_search\_create\_continuous**](#function-dp__search_create_continuous) (const uint8\_t \* code, size\_t code\_len, double sample\_rate, double chip\_rate, double symbol\_rate, double cn0\_dbhz, double doppler\_uncertainty, double pfa, double pd, int noise\_mode, size\_t code\_only\_epochs, double doppler\_rate, const char \*\* why) <br>[_**dp\_correlator\_create\_continuous()**_](correlator__core_8h.md#function-dp_correlator_create_continuous) _saying why it refuses, for an object that passes the reason on. Every argument but the last is that function's._ |
|  void | [**dp\_\_search\_destroy**](#function-dp__search_destroy) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br>[_**dp\_correlator\_destroy()**_](correlator__core_8h.md#function-dp_correlator_destroy) _on a search flavor._ |
|  int | [**dp\_\_search\_dwell\_ends\_in**](#function-dp__search_dwell_ends_in) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, size\_t n) <br>_Would a push of_ `n` _more samples end a dwell?_ |
|  void | [**dp\_\_search\_get\_state**](#function-dp__search_get_state) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, void \* blob) <br>[_**dp\_correlator\_get\_state()**_](correlator__core_8h.md#function-dp_correlator_get_state) _on a search flavor._ |
|  void | [**dp\_\_search\_give\_workers**](#function-dp__search_give_workers) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, [**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* workers, int planned) <br>_Give back what_ [_**dp\_\_search\_take\_workers()**_](correlator__private_8h.md#function-dp__search_take_workers) _took._ |
|  void | [**dp\_\_search\_plan\_threads**](#function-dp__search_plan_threads) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, int n) <br>[_**dp\_correlator\_set\_threads()**_](correlator__core_8h.md#function-dp_correlator_set_threads) _without the start: the count is planned, and the workers start at the first push. For an object that sets its search's default at create, where a pool may set another count before anything is pushed._ |
|  size\_t | [**dp\_\_search\_push**](#function-dp__search_push) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, const float \_Complex \* x, size\_t n\_in, [**dp\_correlator\_hit\_t**](structdp__correlator__hit__t.md) \* out, size\_t max\_out) <br>[_**dp\_correlator\_push()**_](correlator__core_8h.md#function-dp_correlator_push) _on a search flavor._ |
|  void | [**dp\_\_search\_reset**](#function-dp__search_reset) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br>[_**dp\_correlator\_reset()**_](correlator__core_8h.md#function-dp_correlator_reset) _on a search flavor._ |
|  int | [**dp\_\_search\_set\_state**](#function-dp__search_set_state) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, const void \* blob) <br>[_**dp\_correlator\_set\_state()**_](correlator__core_8h.md#function-dp_correlator_set_state) _on a search flavor._ |
|  double | [**dp\_\_search\_sidelobe\_ceiling**](#function-dp__search_sidelobe_ceiling) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, const [**dp\_correlator\_hit\_t**](structdp__correlator__hit__t.md) \* from, const [**dp\_correlator\_hit\_t**](structdp__correlator__hit__t.md) \* to) <br>_A value_ [_**dp\_correlator\_sidelobe\_ratio()**_](correlator__core_8h.md#function-dp_correlator_sidelobe_ratio) _of the same two hits never exceeds, for the cost of a table read._ |
|  size\_t | [**dp\_\_search\_state\_bytes**](#function-dp__search_state_bytes) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br>[_**dp\_correlator\_state\_bytes()**_](correlator__core_8h.md#function-dp_correlator_state_bytes) _on a search flavor._ |
|  int | [**dp\_\_search\_state\_check**](#function-dp__search_state_check) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, const void \* blob) <br>[_**dp\_correlator\_state\_check()**_](correlator__core_8h.md#function-dp_correlator_state_check) _on a search flavor._ |
|  [**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* | [**dp\_\_search\_take\_workers**](#function-dp__search_take_workers) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, int \* planned) <br>_Take a search's workers away, so that it runs on the calling thread._  |
|  void | [**dp\_\_search\_warm**](#function-dp__search_warm) ([**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br>_Use a new search's memory once, so that its first dwell costs what the later ones do._  |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_det\_cmp\_f32\_asc**](#function-dp_det_cmp_f32_asc) (const void \* a, const void \* b) <br> |
|  size\_t | [**dp\_det\_framed\_push**](#function-dp_det_framed_push) (dp\_f32\_framer\_t \* fr, const float \_Complex \* in, size\_t n\_in, void \* result, size\_t max\_results, [**dp\_det\_frame\_step\_fn**](correlator__private_8h.md#typedef-dp_det_frame_step_fn) step, void \* obj, size\_t \* consumed) <br>_The detectors' push: any chunk in through the ring's framer, frames of_ `n` _at hop_`n` _out through_`step` _, never a lost input._ |
|  float | [**dp\_det\_noise\_chunk**](#function-dp_det_noise_chunk) (const float \* mag, size\_t lo, size\_t hi, [**dp\_det\_noise\_mode\_t**](correlator__core_8h.md#enum-dp_det_noise_mode_t) mode) <br>_The per-chunk noise aggregates_  _MEAN, MIN, MAX_ _over bins &#91;lo, hi&#93;, needing no scratch buffer._ |
|  float | [**dp\_det\_noise\_estimate**](#function-dp_det_noise_estimate) (const float \* mag, size\_t lo, size\_t hi, float \* scratch, [**dp\_det\_noise\_mode\_t**](correlator__core_8h.md#enum-dp_det_noise_mode_t) mode) <br>_Aggregate \|corr\| over bins &#91;lo, hi&#93; using the selected mode._  |
|  float | [**dp\_det\_peak\_block\_top**](#function-dp_det_peak_block_top) (const float \* surf, const uint8\_t \* mask, size\_t b0, size\_t b1) <br>_The largest candidate of the cells from_ `b0` _up to, and not including,_`b1` _, or -INFINITY when every one is masked or NaN._ |
|  size\_t | [**dp\_det\_peak\_blocks**](#function-dp_det_peak_blocks) (size\_t len) <br> |
|  size\_t | [**dp\_det\_peak\_list**](#function-dp_det_peak_list) (const float \* surf, size\_t ny, size\_t nx, float gate, size\_t excl\_rows, size\_t excl\_cols, uint8\_t \* mask, [**dp\_det\_peak\_t**](structdp__det__peak__t.md) \* out, size\_t max\_peaks) <br>_The maximum of a surface, iterated with exclusion zones: every peak above a gate, strongest first, at most_ `max_peaks` _of them._ |
|  void | [**dp\_det\_peak\_next**](#function-dp_det_peak_next) (const float \* surf, const uint8\_t \* mask, size\_t k0, size\_t k1, float \* tops, [**dp\_det\_peak\_pick\_t**](structdp__det__peak__pick__t.md) \* pick) <br>_One pick from the values dp\_det\_peak\_tops() kept: raises_ `pick` _to the first maximum of_`[k0, k1)` _if that beats it._ |
|  void | [**dp\_det\_peak\_offer**](#function-dp_det_peak_offer) (const float \* surf, const uint8\_t \* mask, size\_t b0, float top, [**dp\_det\_peak\_pick\_t**](structdp__det__peak__pick__t.md) \* pick) <br> |
|  size\_t | [**dp\_det\_peak\_scan**](#function-dp_det_peak_scan) (const float \* surf, const uint8\_t \* mask, size\_t k0, size\_t k1) <br>_One scan of dp\_det\_peak\_list(): the first maximum of_ `surf` _over the cells_`[k0, k1)` _that_`mask` _leaves as candidates._ |
|  void | [**dp\_det\_peak\_tops**](#function-dp_det_peak_tops) (const float \* surf, const uint8\_t \* mask, size\_t k0, size\_t k1, float \* tops) <br>_The first pass of a list: each block's largest candidate in_ `[k0, k1)` _, into_`tops[0 .. dp_det_peak_blocks (k1 - k0))` _._ |
|  void | [**dp\_det\_peak\_zone**](#function-dp_det_peak_zone) (uint8\_t \* mask, size\_t ny, size\_t nx, size\_t r, size\_t c, size\_t excl\_rows, size\_t excl\_cols) <br>_The exclusion zone of a pick at_ `(r, c)` _, marked into_`mask` _:_`excl_rows` _either side along the rows and_`excl_cols` _along the columns, CIRCULAR on both axes (an FFT bin axis by a circular correlation lag axis), each half-width clamped to half the axis._ |
|  dp\_f32\_t \* | [**dp\_det\_ring\_create**](#function-dp_det_ring_create) (size\_t cap\_min) <br> |
|  size\_t | [**dp\_search\_list\_zone\_cols**](#function-dp_search_list_zone_cols) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br> |
|  size\_t | [**dp\_search\_native\_row**](#function-dp_search_native_row) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, const float \* surf, size\_t row, size\_t col) <br> |
|  int | [**dp\_search\_rate\_better**](#function-dp_search_rate_better) (size\_t h, float stat, float best) <br>_Does hypothesis_ `h's` _statistic_`stat` _replace the best so far,_`best` _? The rule the rate search picks its winner by._ |
|  size\_t | [**dp\_search\_rate\_count\_at**](#function-dp_search_rate_count_at) (size\_t rate\_hyps, size\_t D) <br> |
|  size\_t | [**dp\_search\_resolve\_tile\_alias**](#function-dp_search_resolve_tile_alias) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, size\_t row, size\_t col) <br> |
|  int | [**dp\_search\_tile\_alias\_applies**](#function-dp_search_tile_alias_applies) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br> |
|  size\_t | [**dp\_search\_tile\_alias\_pick**](#function-dp_search_tile_alias_pick) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, size\_t row, const double pw) <br> |
|  double | [**dp\_search\_tile\_alias\_power**](#function-dp_search_tile_alias_power) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st, size\_t row, size\_t col, long h) <br> |
|  size\_t | [**dp\_search\_zone\_cols**](#function-dp_search_zone_cols) (const [**dp\_correlator\_state\_t**](structdp__correlator__state__t.md) \* st) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CORRELATOR\_SEARCH\_EXTRA\_OFF**](correlator__private_8h.md#define-dp_correlator_search_extra_off)  `(sizeof ([**dp\_state\_hdr\_t**](structdp__state__hdr__t.md)) + sizeof (uint64\_t))`<br>_Where a search flavor's_ [_**dp\_search\_extra\_t**_](structdp__search__extra__t.md) _sits in its blob: after the envelope and the flavor word every correlator blob opens with. The one offset get\_state, the check and the tests read it at._ |
| define  | [**DP\_DET\_PEAK\_BLOCK**](correlator__private_8h.md#define-dp_det_peak_block)  `256u`<br> |

## Detailed Description


Not part of the public API. The correlator's detector flavors and the acquisition engine include it (docs/design/correlator.md section 2: the stream and detection layers, once). 


    
## Public Types Documentation




### typedef dp\_det\_frame\_step\_fn 

_One frame's work for dp\_det\_framed\_push(): correlate_ `frame` _and, on a dump that passes the gate, write ONE result at index_`slot` _of_`result` _. Returns 1 if it wrote one, 0 if not_ _never more._
```C++
typedef int(* dp_det_frame_step_fn) (void *obj, const float _Complex *frame, void *result, size_t slot);
```




<hr>
## Public Functions Documentation




### function dp\_\_correlator\_dwell\_fill\_at 

[_**dp\_correlator\_dwell\_fill()**_](correlator__core_8h.md#function-dp_correlator_dwell_fill) _as it was_`back` _samples ago; 0 before the engine's first sample._
```C++
double dp__correlator_dwell_fill_at (
    const dp_correlator_state_t * state,
    double back
) 
```





**Parameters:**


* `state` The engine. 
* `back` Samples to look back from the newest one taken, &gt;= 0. 



**Returns:**

The fill, as [**dp\_correlator\_dwell\_fill()**](correlator__core_8h.md#function-dp_correlator_dwell_fill) gives it. 





        

<hr>



### function dp\_\_search\_consumed 

[_**dp\_correlator\_consumed()**_](correlator__core_8h.md#function-dp_correlator_consumed) _on a search flavor._
```C++
size_t dp__search_consumed (
    const dp_correlator_state_t * st
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 



**Returns:**

Samples the last push took. 





        

<hr>



### function dp\_\_search\_create\_continuous 

[_**dp\_correlator\_create\_continuous()**_](correlator__core_8h.md#function-dp_correlator_create_continuous) _saying why it refuses, for an object that passes the reason on. Every argument but the last is that function's._
```C++
dp_correlator_state_t * dp__search_create_continuous (
    const uint8_t * code,
    size_t code_len,
    double sample_rate,
    double chip_rate,
    double symbol_rate,
    double cn0_dbhz,
    double doppler_uncertainty,
    double pfa,
    double pd,
    int noise_mode,
    size_t code_only_epochs,
    double doppler_rate,
    const char ** why
) 
```





**Parameters:**


* `code` Its code chips, 0 or 1. 
* `code_len` Its chips in `code`. 
* `sample_rate` Its input sample rate, Hz. 
* `chip_rate` Its chip rate, Hz. 
* `symbol_rate` Its symbol rate, Hz. 
* `cn0_dbhz` Its design C/N0, dB-Hz. 
* `doppler_uncertainty` Its Doppler search half-width, Hz. 
* `pfa` Its false-alarm probability. 
* `pd` Its detection probability. 
* `noise_mode` Its noise reference. 
* `code_only_epochs` Its unmodulated code periods. 
* `doppler_rate` Its Doppler rate, Hz/s. 
* `why` On refusal, a sentence that opens with "Correlator: " and names the argument, good until this thread's next refusal; untouched otherwise, and when memory runs out. May be NULL. 



**Returns:**

The search, or NULL when refused or out of memory. 





        

<hr>



### function dp\_\_search\_destroy 

[_**dp\_correlator\_destroy()**_](correlator__core_8h.md#function-dp_correlator_destroy) _on a search flavor._
```C++
void dp__search_destroy (
    dp_correlator_state_t * st
) 
```





**Parameters:**


* `st` A search flavor; may be NULL. 




        

<hr>



### function dp\_\_search\_dwell\_ends\_in 

_Would a push of_ `n` _more samples end a dwell?_
```C++
int dp__search_dwell_ends_in (
    const dp_correlator_state_t * st,
    size_t n
) 
```



For a caller that plans its work: the dwell's end is where a search does most of it at once. A push with room for every hit ends a dwell exactly when this says so.




**Parameters:**


* `st` A search flavor (non-NULL). 
* `n` Samples the push would be given. 



**Returns:**

1 or 0. 





        

<hr>



### function dp\_\_search\_get\_state 

[_**dp\_correlator\_get\_state()**_](correlator__core_8h.md#function-dp_correlator_get_state) _on a search flavor._
```C++
void dp__search_get_state (
    const dp_correlator_state_t * st,
    void * blob
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 
* `blob` Destination, [**dp\_\_search\_state\_bytes()**](correlator__private_8h.md#function-dp__search_state_bytes) bytes. 




        

<hr>



### function dp\_\_search\_give\_workers 

_Give back what_ [_**dp\_\_search\_take\_workers()**_](correlator__private_8h.md#function-dp__search_take_workers) _took._
```C++
void dp__search_give_workers (
    dp_correlator_state_t * st,
    dp_pool_t * workers,
    int planned
) 
```





**Parameters:**


* `st` The same search. 
* `workers` What the call returned. 
* `planned` What it wrote. 




        

<hr>



### function dp\_\_search\_plan\_threads 

[_**dp\_correlator\_set\_threads()**_](correlator__core_8h.md#function-dp_correlator_set_threads) _without the start: the count is planned, and the workers start at the first push. For an object that sets its search's default at create, where a pool may set another count before anything is pushed._
```C++
void dp__search_plan_threads (
    dp_correlator_state_t * st,
    int n
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 
* `n` Thread count, as [**dp\_correlator\_set\_threads()**](correlator__core_8h.md#function-dp_correlator_set_threads) takes it. 




        

<hr>



### function dp\_\_search\_push 

[_**dp\_correlator\_push()**_](correlator__core_8h.md#function-dp_correlator_push) _on a search flavor._
```C++
size_t dp__search_push (
    dp_correlator_state_t * st,
    const float _Complex * x,
    size_t n_in,
    dp_correlator_hit_t * out,
    size_t max_out
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 
* `x` Input, `n_in` complex samples. 
* `n_in` Samples in `x`. 
* `out` Hits, room for `max_out`. 
* `max_out` Capacity of `out`. 



**Returns:**

Hits written. 





        

<hr>



### function dp\_\_search\_reset 

[_**dp\_correlator\_reset()**_](correlator__core_8h.md#function-dp_correlator_reset) _on a search flavor._
```C++
void dp__search_reset (
    dp_correlator_state_t * st
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 




        

<hr>



### function dp\_\_search\_set\_state 

[_**dp\_correlator\_set\_state()**_](correlator__core_8h.md#function-dp_correlator_set_state) _on a search flavor._
```C++
int dp__search_set_state (
    dp_correlator_state_t * st,
    const void * blob
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 
* `blob` Source blob. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID with `st` unchanged. 





        

<hr>



### function dp\_\_search\_sidelobe\_ceiling 

_A value_ [_**dp\_correlator\_sidelobe\_ratio()**_](correlator__core_8h.md#function-dp_correlator_sidelobe_ratio) _of the same two hits never exceeds, for the cost of a table read._
```C++
double dp__search_sidelobe_ceiling (
    dp_correlator_state_t * st,
    const dp_correlator_hit_t * from,
    const dp_correlator_hit_t * to
) 
```



The ratio builds a row of transforms for a hit it has not read against before, and a pick mostly needs only to know that a sidelobe is too small, or the peak too strong, for it to matter. The first call builds the table, lag\_bins columns of 65 floats and two a tile; make it where a stall does no harm.


It is a bound by derivation (correlator\_core.c), so it holds at every Doppler and wherever the emitter's code wraps inside the epoch. The wrap matters: off a whole epoch rate the mix does not close over a period, and the part of the code past the wrap turns by the rest. [**dp\_correlator\_dsl\_db()**](correlator__core_8h.md#function-dp_correlator_dsl_db) reads one wrap, at the period's start, so it is no such bound: on Gold-1023 the largest sidelobe is 0.120 of the peak there and 0.135 over every wrap, 0.477 of an epoch rate off the tile. The ratio places the wrap where the hit's lag has it.




**Parameters:**


* `st` A search flavor (non-NULL). 
* `from` The hit whose emitter's sidelobes are bounded. 
* `to` The hit whose cell they are bounded at. 



**Returns:**

The ceiling, from 0 to 1; 1 where the engine has none (a code too short, or a replica whose samples differ in magnitude). 





        

<hr>



### function dp\_\_search\_state\_bytes 

[_**dp\_correlator\_state\_bytes()**_](correlator__core_8h.md#function-dp_correlator_state_bytes) _on a search flavor._
```C++
size_t dp__search_state_bytes (
    const dp_correlator_state_t * st
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 



**Returns:**

The blob size, bytes. 





        

<hr>



### function dp\_\_search\_state\_check 

[_**dp\_correlator\_state\_check()**_](correlator__core_8h.md#function-dp_correlator_state_check) _on a search flavor._
```C++
int dp__search_state_check (
    const dp_correlator_state_t * st,
    const void * blob
) 
```





**Parameters:**


* `st` A search flavor (non-NULL). 
* `blob` Candidate blob. 



**Returns:**

DP\_OK or DP\_ERR\_INVALID; `st` is never written. 





        

<hr>



### function dp\_\_search\_take\_workers 

_Take a search's workers away, so that it runs on the calling thread._ 
```C++
dp_pool_t * dp__search_take_workers (
    dp_correlator_state_t * st,
    int * planned
) 
```



For a search that is itself a task of a caller's worker pool: it must wake no workers of its own. The count asked for ([**dp\_correlator\_set\_threads()**](correlator__core_8h.md#function-dp_correlator_set_threads)) stands, and the state blob with it. Every stage gives the same bytes on any count, so taking them between two pushes changes no result.




**Parameters:**


* `st` A search flavor (non-NULL). 
* `planned` The planned count, for [**dp\_\_search\_give\_workers()**](correlator__private_8h.md#function-dp__search_give_workers). 



**Returns:**

Its workers, or NULL when it has none yet. 





        

<hr>



### function dp\_\_search\_warm 

_Use a new search's memory once, so that its first dwell costs what the later ones do._ 
```C++
void dp__search_warm (
    dp_correlator_state_t * st
) 
```



Runs one block of zeros through the search on the calling thread, builds the planned workers' scratch ([**dp\_\_search\_plan\_threads()**](correlator__private_8h.md#function-dp__search_plan_threads)), and resets. It starts no worker, and the search is left as a new one: its state blob and its results are those of a search never warmed (doppler#4048).




**Parameters:**


* `st` A search flavor (non-NULL) that has been fed nothing and has no telemetry or surface sink attached. 




        

<hr>
## Public Static Functions Documentation




### function dp\_det\_cmp\_f32\_asc 

```C++
static int dp_det_cmp_f32_asc (
    const void * a,
    const void * b
) 
```




<hr>



### function dp\_det\_framed\_push 

_The detectors' push: any chunk in through the ring's framer, frames of_ `n` _at hop_`n` _out through_`step` _, never a lost input._
```C++
static inline size_t dp_det_framed_push (
    dp_f32_framer_t * fr,
    const float _Complex * in,
    size_t n_in,
    void * result,
    size_t max_results,
    dp_det_frame_step_fn step,
    void * obj,
    size_t * consumed
) 
```



[**dp\_correlator\_push()**](correlator__core_8h.md#function-dp_correlator_push) is this, with the detector flavors' step. Each frame yields at most one result, so the framer is fed only what completes as many WHOLE frames as `result` has room for, and no partial frame past them  dp\_f32\_framer\_feed\_frames(), the rule acq shares  and every frame fed is drained before the next feed. That makes a batch exact rather than an estimate: a batch can never write past the room (each frame takes at most one slot) or strand a whole frame in the framer (all are drained). Break either and the push overfills `result` or strands frames; acq breaks the first (a dump reports several peaks), which is why it has its own drain.


Once `result` is full  and with no room it is full from the start  the push takes the rest of its input only if the rest completes no frame (dp\_f32\_framer\_feed\_carry()): that rest is then the carry, taken without loss. Otherwise it takes nothing more, so a push that stops short of its input stops on a frame boundary, never part-way into a frame it cannot report. A caller that cannot resume (Python: one call per push) loses only what a push leaves, and stays frame-aligned when that is a whole number of frames. A resume loop needs room for at least one: with none, a push takes nothing that completes a frame. Input that runs out mid-frame is the carry, held for the next call.




**Parameters:**


* `fr` The object's framer. 
* `in` Input samples. 
* `n_in` Samples in `in`. 
* `result` The caller's results, handed to `step`. 
* `max_results` Room in `result`. 
* `step` The object's per-frame work. 
* `obj` Handed to `step`. 
* `consumed` Set to the samples of `in` this push took. 



**Returns:**

Results written. 





        

<hr>



### function dp\_det\_noise\_chunk 

_The per-chunk noise aggregates_  _MEAN, MIN, MAX_ _over bins &#91;lo, hi&#93;, needing no scratch buffer._
```C++
static inline float dp_det_noise_chunk (
    const float * mag,
    size_t lo,
    size_t hi,
    dp_det_noise_mode_t mode
) 
```



MEDIAN has no per-chunk form (it must sort the whole range), so it is not computed here and returns 0; use dp\_det\_noise\_estimate() for it. A caller that works a chunk at a time (acq's parallel tiles) calls THIS, so it cannot even ask for a median without a scratch buffer: the invariant is in the signature, not in a NULL passed to something that would dereference it.




**Parameters:**


* `mag` Magnitude vector (length &gt;= hi+1). 
* `lo` First bin, inclusive. 
* `hi` Last bin, inclusive. 
* `mode` DP\_DET\_NOISE\_MEAN, DP\_DET\_NOISE\_MIN or DP\_DET\_NOISE\_MAX. 



**Returns:**

The aggregate; 0 if lo &gt; hi or mode is DP\_DET\_NOISE\_MEDIAN. 





        

<hr>



### function dp\_det\_noise\_estimate 

_Aggregate \|corr\| over bins &#91;lo, hi&#93; using the selected mode._ 
```C++
static inline float dp_det_noise_estimate (
    const float * mag,
    size_t lo,
    size_t hi,
    float * scratch,
    dp_det_noise_mode_t mode
) 
```



Returns 0 if lo &gt; hi (empty range) — the caller maps that to test\_stat=0.




**Parameters:**


* `mag` Magnitude vector (length &gt;= hi+1). 
* `lo` First bin, inclusive. 
* `hi` Last bin, inclusive. 
* `scratch` Caller-allocated buffer of length &gt;= (hi-lo+1) floats; used only for DP\_DET\_NOISE\_MEDIAN (avoids a heap alloc per push). 
* `mode` Aggregation mode. 



**Returns:**

Aggregated noise estimate, or 0 if lo &gt; hi. 





        

<hr>



### function dp\_det\_peak\_block\_top 

_The largest candidate of the cells from_ `b0` _up to, and not including,_`b1` _, or -INFINITY when every one is masked or NaN._
```C++
static inline float dp_det_peak_block_top (
    const float * surf,
    const uint8_t * mask,
    size_t b0,
    size_t b1
) 
```



Lane-wise, so the compiler vectorizes it. A NaN enters as -INFINITY, like a masked cell: a NaN is never a candidate (U2 of docs/design/archive/correlator-step3.md), and mapping it out here means no max instruction the compiler picks under -ffast-math (FMAX propagates a NaN, FMAXNM drops it) ever sees one. `x != x` needs NaNs honoured: every doppler build passes -fno-finite-math-only (CMakeLists.txt, with its canary); a consumer of this installed header under a bare -ffast-math (or clang-cl /fp:fast) folds the test away and loses the rule. 


        

<hr>



### function dp\_det\_peak\_blocks 

```C++
static inline size_t dp_det_peak_blocks (
    size_t len
) 
```



Blocks a range of `len` cells is cut into, the last one partial. 


        

<hr>



### function dp\_det\_peak\_list 

_The maximum of a surface, iterated with exclusion zones: every peak above a gate, strongest first, at most_ `max_peaks` _of them._
```C++
static inline size_t dp_det_peak_list (
    const float * surf,
    size_t ny,
    size_t nx,
    float gate,
    size_t excl_rows,
    size_t excl_cols,
    uint8_t * mask,
    dp_det_peak_t * out,
    size_t max_peaks
) 
```



The one argmax under both detectors (docs/design/async-dsss-receiver.md §7.1). Each pick is the largest unmasked cell; if it is not above `gate` the list ends there (the gate is `eta` in the surface's own units, so a second peak is another draw from the same cells against the same union bound  the threshold does not change with the list). A pick's zone  `excl_rows` either side along the rows and `excl_cols` along the columns, CIRCULAR on both axes, since every surface this serves is an FFT bin axis by a circular correlation lag axis  is masked so the emitter just reported cannot be reported again from its own shoulders; outside the zone a second emitter has its own maximum. The zone is therefore the detector's resolution, and it is the caller's to size from the code and the dwell (one Doppler bin by one chip: the main lobe's first nulls).


`mask` is the caller's, `ny * nx` bytes, initialised by the caller: 0 for a candidate cell, non-zero for one that is never a candidate (a Doppler band the engine does not search). On return every listed peak's zone is marked as well. Nothing here allocates, and the cost is `max_peaks` scans of the surface plus the zones  the duration rule of §5.1.


\*\*`mask` may be NULL when `max_peaks` is 1.\*\* The mask exists to carry a pick's zone to the next pick; with one pick there is no next, and every cell is a candidate. The call is then the classic detector's own loop  one pass, one compare per cell, nothing written  rather than a mask cleared over the surface and read back once per cell for a zone that is never applied. Measured (doppler#1208): the masked form at one peak cost `detector2d::push` 22-43%. A NULL mask with `max_peaks > 1` is a caller error and lists one peak.




**Parameters:**


* `surf` The surface, row-major `ny x nx`. 
* `ny` Its geometry. 
* `gate` A peak must exceed this (strictly) to be listed. 
* `excl_rows` Zone half-width along rows (0 = the row alone). 
* `excl_cols` Zone half-width along columns (0 = the column alone). 
* `mask` `ny * nx` bytes, 0 = candidate; updated in place. 
* `out` Receives up to `max_peaks` peaks, strongest first. 
* `max_peaks` Capacity of `out`. 



**Returns:**

Peaks listed (0 when nothing exceeds the gate). 





        

<hr>



### function dp\_det\_peak\_next 

_One pick from the values dp\_det\_peak\_tops() kept: raises_ `pick` _to the first maximum of_`[k0, k1)` _if that beats it._
```C++
static inline void dp_det_peak_next (
    const float * surf,
    const uint8_t * mask,
    size_t k0,
    size_t k1,
    float * tops,
    dp_det_peak_pick_t * pick
) 
```



A block is read again only when its bound beats the pick so far, and its bound then becomes its true value under `mask`. Chained over consecutive ranges with one `pick`, the result is the cell dp\_det\_peak\_scan() finds in one scan over them all, whatever the ranges. Rescanning every cell once a pick was over half the caller's own time in a slow AsyncDsssPool push (doppler#3795).


The one difference from dp\_det\_peak\_scan(): a candidate whose value is -INFINITY is not picked, because that is how a block with no candidate reads. A decided surface holds magnitudes or powers, never one.




**Parameters:**


* `surf` The surface, unchanged since dp\_det\_peak\_tops(). 
* `mask` Its mask, cells added to it at most. 
* `k0` First cell of the range, as dp\_det\_peak\_tops() was given it. 
* `k1` One past its last. 
* `tops` The range's kept values; tightened in place. 
* `pick` The pick so far; raised in place. 




        

<hr>



### function dp\_det\_peak\_offer 

```C++
static inline void dp_det_peak_offer (
    const float * surf,
    const uint8_t * mask,
    size_t b0,
    float top,
    dp_det_peak_pick_t * pick
) 
```



Offer a pick the block starting at `b0`, whose largest candidate is `top`. Strict `>`: of equal maxima the first one offered stays. 


        

<hr>



### function dp\_det\_peak\_scan 

_One scan of dp\_det\_peak\_list(): the first maximum of_ `surf` _over the cells_`[k0, k1)` _that_`mask` _leaves as candidates._
```C++
static size_t dp_det_peak_scan (
    const float * surf,
    const uint8_t * mask,
    size_t k0,
    size_t k1
) 
```



Returns the cell, or `k1` when no cell in the range is a candidate. A NaN cell is never a candidate (U2 of docs/design/archive/correlator-step3.md), on either path: a range of NaNs returns `k1`, as a fully masked one does. The pick is the FIRST maximum (strict `>`). `mask` may be NULL: every cell is then a candidate, and the loop is the plain argmax on purpose  a four-lane unrolled form runs 4x faster in isolation but moves detector2d::push by nothing measurable (doppler#1208), so the simple one stays.


Masked, it takes each block's largest candidate (dp\_det\_peak\_block\_top()) and looks for the cell only in a block that beats the pick so far; test\_correlator\_detector\_2d.c holds it to the plain loop over multi-block surfaces. A list that picks more than once from one surface keeps the blocks' values instead, over the same helper: dp\_det\_peak\_tops() and dp\_det\_peak\_next(). 


        

<hr>



### function dp\_det\_peak\_tops 

_The first pass of a list: each block's largest candidate in_ `[k0, k1)` _, into_`tops[0 .. dp_det_peak_blocks (k1 - k0))` _._
```C++
static inline void dp_det_peak_tops (
    const float * surf,
    const uint8_t * mask,
    size_t k0,
    size_t k1,
    float * tops
) 
```



What a kept value means afterwards: an UPPER BOUND on its block. A listed pick's zone only masks cells, and masking can only lower a block's largest candidate, never raise it. So while the surface is not rewritten and no cell is unmasked, dp\_det\_peak\_next() may skip a block on its kept value alone. 


        

<hr>



### function dp\_det\_peak\_zone 

_The exclusion zone of a pick at_ `(r, c)` _, marked into_`mask` _:_`excl_rows` _either side along the rows and_`excl_cols` _along the columns, CIRCULAR on both axes (an FFT bin axis by a circular correlation lag axis), each half-width clamped to half the axis._
```C++
static void dp_det_peak_zone (
    uint8_t * mask,
    size_t ny,
    size_t nx,
    size_t r,
    size_t c,
    size_t excl_rows,
    size_t excl_cols
) 
```




<hr>



### function dp\_det\_ring\_create 

```C++
static inline dp_f32_t * dp_det_ring_create (
    size_t cap_min
) 
```




<hr>



### function dp\_search\_list\_zone\_cols 

```C++
static inline size_t dp_search_list_zone_cols (
    const dp_correlator_state_t * st
) 
```




<hr>



### function dp\_search\_native\_row 

```C++
static inline size_t dp_search_native_row (
    const dp_correlator_state_t * st,
    const float * surf,
    size_t row,
    size_t col
) 
```




<hr>



### function dp\_search\_rate\_better 

_Does hypothesis_ `h's` _statistic_`stat` _replace the best so far,_`best` _? The rule the rate search picks its winner by._
```C++
static inline int dp_search_rate_better (
    size_t h,
    float stat,
    float best
) 
```



Hypothesis 0 always wins the first place, whatever it reads: a dwell whose every statistic is NaN (a power that overflows float is inf/inf) would otherwise fail `stat > best` at every hypothesis, pick none, and leave the search restoring the PREVIOUS dwell's winning surface. After it, a hypothesis must beat the best strictly, so a NaN never displaces one and ties keep the earlier.


Unit-tested as a rule on NaN / inf / finite values, because the end-to-end route to a NaN statistic (a float power overflowing) depends on the compiler's code generation and differs between Release and Debug. 


        

<hr>



### function dp\_search\_rate\_count\_at 

```C++
static inline size_t dp_search_rate_count_at (
    size_t rate_hyps,
    size_t D
) 
```




<hr>



### function dp\_search\_resolve\_tile\_alias 

```C++
static inline size_t dp_search_resolve_tile_alias (
    const dp_correlator_state_t * st,
    size_t row,
    size_t col
) 
```




<hr>



### function dp\_search\_tile\_alias\_applies 

```C++
static inline int dp_search_tile_alias_applies (
    const dp_correlator_state_t * st
) 
```




<hr>



### function dp\_search\_tile\_alias\_pick 

```C++
static inline size_t dp_search_tile_alias_pick (
    const dp_correlator_state_t * st,
    size_t row,
    const double pw
) 
```




<hr>



### function dp\_search\_tile\_alias\_power 

```C++
static inline double dp_search_tile_alias_power (
    const dp_correlator_state_t * st,
    size_t row,
    size_t col,
    long h
) 
```




<hr>



### function dp\_search\_zone\_cols 

```C++
static inline size_t dp_search_zone_cols (
    const dp_correlator_state_t * st
) 
```




<hr>
## Macro Definition Documentation





### define DP\_CORRELATOR\_SEARCH\_EXTRA\_OFF 

_Where a search flavor's_ [_**dp\_search\_extra\_t**_](structdp__search__extra__t.md) _sits in its blob: after the envelope and the flavor word every correlator blob opens with. The one offset get\_state, the check and the tests read it at._
```C++
#define DP_CORRELATOR_SEARCH_EXTRA_OFF `(sizeof ( dp_state_hdr_t ) + sizeof (uint64_t))`
```




<hr>



### define DP\_DET\_PEAK\_BLOCK 

```C++
#define DP_DET_PEAK_BLOCK `256u`
```



Cells in one block of a masked scan: the unit dp\_det\_peak\_tops() keeps a value for and dp\_det\_peak\_next() reads again. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/correlator/correlator_private.h`

