

# File dp\_tlm\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_tlm**](dir_6b0129a28aff69bb09c5c8857f722994.md) **>** [**dp\_tlm\_core.h**](dp__tlm__core_8h.md)

[Go to the source code of this file](dp__tlm__core_8h_source.md)

_Lightweight scalar telemetry taps for running DSP objects._ [More...](#detailed-description)

* `#include "doppler/buffer/buffer.h"`
* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include <string.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_tlm**](structdp__tlm.md) <br>_Telemetry context: probe registry + SPSC record ring._  |
| struct | [**dp\_tlm\_at\_t**](structdp__tlm__at__t.md) <br>_A place on a stream of samples: a whole sample and a fraction._  |
| struct | [**dp\_tlm\_count**](structdp__tlm__count.md) <br>_An attached object's sample count, numbered as its caller numbers it._  |
| struct | [**dp\_tlm\_enable\_t**](structdp__tlm__enable__t.md) <br>_One enable: what it is, how it is placed, and its latest event._  |
| struct | [**dp\_tlm\_probe\_t**](structdp__tlm__probe__t.md) <br>_Per-probe registry entry: name, enable, thinning and accounting._  |
| struct | [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) <br>_One telemetry sample: a probe's scalar value at an input sample._  |
| struct | [**dp\_tlm\_span\_t**](structdp__tlm__span__t.md) <br>_One stretch of samples numbered in step: see_ [_**dp\_tlm\_count()**_](structdp__tlm__count.md) _._ |
| struct | [**dp\_tlm\_stats\_t**](structdp__tlm__stats__t.md) <br>_Context-wide counters, snapshotted together._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_\_tlm\_\_core\_8h\_1a99fb83031ce9923c84392b4e92f956b5**](#enum-dp__tlm__core_8h_1a99fb83031ce9923c84392b4e92f956b5)  <br> |
| typedef struct dp\_tlm\_capture | [**dp\_tlm\_capture\_t**](#typedef-dp_tlm_capture_t)  <br> |
| typedef [**dp\_tlm\_at\_t**](structdp__tlm__at__t.md)(\* | [**dp\_tlm\_carry\_fn**](#typedef-dp_tlm_carry_fn)  <br>_Carries a place on one stream to the stream that feeds it._  |
| typedef struct [**dp\_tlm\_count**](structdp__tlm__count.md) | [**dp\_tlm\_count\_t**](#typedef-dp_tlm_count_t)  <br> |
| typedef char | [**dp\_tlm\_rec\_fits\_slot**](#typedef-dp_tlm_rec_fits_slot)  <br> |
| typedef [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) | [**dp\_tlm\_state\_t**](#typedef-dp_tlm_state_t)  <br>_jm's spelling of_ [_**dp\_tlm\_t**_](dp__tlm__core_8h.md#typedef-dp_tlm_t) _._ |
| typedef struct [**dp\_tlm**](structdp__tlm.md) | [**dp\_tlm\_t**](#typedef-dp_tlm_t)  <br>_Telemetry context: probe registry + SPSC record ring._  |
| typedef struct dp\_tlm\_window | [**dp\_tlm\_window\_t**](#typedef-dp_tlm_window_t)  <br> |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_tlm\_avail**](#function-dp_tlm_avail) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Records currently readable, without consuming them._  |
|  size\_t | [**dp\_tlm\_block\_bound**](#function-dp_tlm_block_bound) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, size\_t block\_samples) <br>_Records this context can emit while processing_ `block_samples` _inputs — the number that makes drops preventable._ |
|  uint64\_t | [**dp\_tlm\_cadence**](#function-dp_tlm_cadence) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int id, uint32\_t \* sampler) <br>_The cadence whose records a probe carries, and which sampler._  |
|  size\_t | [**dp\_tlm\_capacity**](#function-dp_tlm_capacity) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Ring capacity in records._  |
|  [**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) \* | [**dp\_tlm\_count**](#function-dp_tlm_count) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* prefix, uint64\_t start) <br>_Makes an object's sample count, or starts it over. Setup._  |
|  [**dp\_tlm\_at\_t**](structdp__tlm__at__t.md) | [**dp\_tlm\_count\_carry**](#function-dp_tlm_count_carry) (const void \* count, [**dp\_tlm\_at\_t**](structdp__tlm__at__t.md) at) <br>_Renumbers a place on the object's own count as the caller does._  |
|  void | [**dp\_tlm\_count\_renumber\_**](#function-dp_tlm_count_renumber_) ([**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) \* c) <br>_Takes the caller's new index for the block that begins where the count stands; the seldom part of_ [_**dp\_tlm\_count\_take()**_](dp__tlm__core_8h.md#function-dp_tlm_count_take) _, and internal to it._ |
|  void | [**dp\_tlm\_count\_restart**](#function-dp_tlm_count_restart) ([**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) \* c, uint64\_t start) <br>_Starts a count over at_ `start` _, forgetting every jump._ |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) int64\_t | [**dp\_tlm\_count\_take**](#function-dp_tlm_count_take) ([**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) \* c, size\_t n) <br>_Takes a block: numbers it, and counts its samples._  |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**dp\_tlm\_create**](#function-dp_tlm_create) (size\_t ring\_records) <br>_Creates a telemetry context with a ring of_ `ring_records` _slots._ |
|  void | [**dp\_tlm\_demux**](#function-dp_tlm_demux) (const [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* recs, size\_t n, float \*const \* values, uint64\_t \*const \* index, const size\_t \* caps, size\_t nbuf) <br>_Splits_ `recs` _into per-probe value (and sample-index) buffers._ |
|  void | [**dp\_tlm\_demux\_counts**](#function-dp_tlm_demux_counts) (const [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* recs, size\_t n, size\_t \* counts, size\_t ncounts) <br>_Counts each probe's records in_ `recs` _, in ONE pass._ |
|  void | [**dp\_tlm\_destroy**](#function-dp_tlm_destroy) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Destroys a context and its ring. NULL-safe._  |
|  uint64\_t | [**dp\_tlm\_dropped**](#function-dp_tlm_dropped) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Total records dropped on ring overrun._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_tlm\_emit**](#function-dp_tlm_emit) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int32\_t id, double v) <br>_Records one scalar for probe_ `id` _. The hot-path primitive._ |
|  int | [**dp\_tlm\_emit\_checked**](#function-dp_tlm_emit_checked) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int32\_t id, double v) <br>_Validating_ [_**dp\_tlm\_emit()**_](dp__tlm__core_8h.md#function-dp_tlm_emit) _: refuses an id the registry never issued._ |
|  uint64\_t | [**dp\_tlm\_emitted**](#function-dp_tlm_emitted) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int id) <br>_Records written for probe_ `id` _(post-decimation, post-drop)._ |
|  int | [**dp\_tlm\_enable**](#function-dp_tlm_enable) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* name) <br>_Registers an enable: an event that probes can report on. Setup._  |
|  int | [**dp\_tlm\_enable\_carry**](#function-dp_tlm_enable_carry) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int enable, [**dp\_tlm\_carry\_fn**](dp__tlm__core_8h.md#typedef-dp_tlm_carry_fn) fn, const void \* owner) <br>_Adds a carry to an enable: one step from its part to the input._  |
|  int | [**dp\_tlm\_enable\_delay**](#function-dp_tlm_enable_delay) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int enable, double samples) <br>_States an enable's pipeline delay, for a capture's sidecar._  |
|  int | [**dp\_tlm\_enable\_restart**](#function-dp_tlm_enable_restart) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int enable, uint64\_t first) <br>_Starts an enable's events over: the next one is number_ `first` _._ |
|  void | [**dp\_tlm\_flush**](#function-dp_tlm_flush) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Writes the windows that are complete but still open._  |
|  void | [**dp\_tlm\_hold**](#function-dp_tlm_hold) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, size\_t samples) <br>_An object states the most input samples it holds, as it attaches._  |
|  int | [**dp\_tlm\_is\_sampler\_**](#function-dp_tlm_is_sampler_) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int id) <br>_Whether a probe is a cadence's sampler's own. Internal._  |
|  [**JM\_FORCEINLINE**](jm__perf_8h.md#define-jm_forceinline) void | [**dp\_tlm\_latch**](#function-dp_tlm_latch) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int32\_t enable, [**dp\_tlm\_at\_t**](structdp__tlm__at__t.md) at) <br>_An enable fired: count the event and place it on the input._  |
|  int | [**dp\_tlm\_name\_join**](#function-dp_tlm_name_join) (char name, const char \* prefix, const char \* suffix) <br>_Builds a probe name_ `"<prefix>.<suffix>"` _into a fixed buffer, or refuses if it would not fit._ |
|  int | [**dp\_tlm\_name\_under**](#function-dp_tlm_name_under) (const char \* name, const char \* prefix) <br>_Whether_ `name` _is_`prefix` _, or stands under it._ |
|  size\_t | [**dp\_tlm\_placed**](#function-dp_tlm_placed) (const [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* recs, size\_t n, [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* out) <br>_Takes out the records of events that have no place on the input._  |
|  int | [**dp\_tlm\_probe**](#function-dp_tlm_probe) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* name, uint32\_t decim) <br>_Registers (or re-registers) a named probe. Setup path, not hot._  |
|  size\_t | [**dp\_tlm\_probe\_count**](#function-dp_tlm_probe_count) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Number of registered probes._  |
|  int | [**dp\_tlm\_probe\_id**](#function-dp_tlm_probe_id) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* name) <br>_Looks up a probe id by name;_ [_**DP\_ERR\_INVALID**_](clib__common_8h.md#define-dp_err_invalid) _if unknown._ |
|  int | [**dp\_tlm\_probe\_id\_at**](#function-dp_tlm_probe_id_at) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, size\_t i) <br>_Probe id at registry slot_ `i` _. Always_`i` _— ids ARE slots._ |
|  const char \* | [**dp\_tlm\_probe\_name**](#function-dp_tlm_probe_name) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, int id) <br>_Probe name for_ `id` _, or NULL if out of range._ |
|  int | [**dp\_tlm\_probe\_on**](#function-dp_tlm_probe_on) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* name, uint32\_t decim, int enable) <br>_Registers a probe on an enable._ [_**dp\_tlm\_probe()**_](dp__tlm__core_8h.md#function-dp_tlm_probe) _in all else._ |
|  size\_t | [**dp\_tlm\_read**](#function-dp_tlm_read) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, size\_t n, [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* out, size\_t max\_out) <br>_Drains records into_ `out` _. Non-blocking._ |
|  size\_t | [**dp\_tlm\_read\_max\_out**](#function-dp_tlm_read_max_out) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Upper bound on what_ [_**dp\_tlm\_read()**_](dp__tlm__core_8h.md#function-dp_tlm_read) _can return right now._ |
|  size\_t | [**dp\_tlm\_read\_placed**](#function-dp_tlm_read_placed) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, size\_t n, [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* out, size\_t max\_out) <br>_Drains as_ [_**dp\_tlm\_read()**_](dp__tlm__core_8h.md#function-dp_tlm_read) _does, without the events that have no place._ |
|  int | [**dp\_tlm\_resize**](#function-dp_tlm_resize) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, size\_t records) <br>_Replaces the ring with one holding at least_ `records` _._ |
|  void | [**dp\_tlm\_sample\_**](#function-dp_tlm_sample_) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, [**dp\_tlm\_probe\_t**](structdp__tlm__probe__t.md) \* p, uint64\_t n, float v) <br>_One report of a probe on a cadence; internal to_ [_**dp\_tlm\_emit()**_](dp__tlm__core_8h.md#function-dp_tlm_emit) _._ |
|  int | [**dp\_tlm\_set\_cadence**](#function-dp_tlm_set_cadence) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* name, uint64\_t samples, const char \* sampler) <br>_Puts probes on a cadence in input samples, by name or prefix._  |
|  int | [**dp\_tlm\_set\_decim**](#function-dp_tlm_set_decim) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const char \* name, uint32\_t decim) <br>_Retunes an EXISTING probe's decimation, by name._  |
|  int | [**dp\_tlm\_stamps**](#function-dp_tlm_stamps) (const [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) \* recs, size\_t n, const uint64\_t \* index, const int64\_t \* ns, size\_t n\_blocks, double fs, int64\_t \* out) <br>_Each record's timestamp, on the clock that stamped the blocks._  |
|  [**dp\_tlm\_stats\_t**](structdp__tlm__stats__t.md) | [**dp\_tlm\_stats**](#function-dp_tlm_stats) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Snapshots the context's counters. Zeroed for a NULL context._  |
|  uint64\_t | [**dp\_tlm\_unplaced**](#function-dp_tlm_unplaced) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t) <br>_Events without a place that_ [_**dp\_tlm\_read\_placed()**_](dp__tlm__core_8h.md#function-dp_tlm_read_placed) _has left out._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_tlm\_has\_room\_for**](#function-dp_tlm_has_room_for) (const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* want) <br>_Whether every probe and enable registered on_ `want` _would also register on_`t:` _the names_`t` _lacks fit in its free slots._ |
|  void | [**dp\_tlm\_set\_now**](#function-dp_tlm_set_now) ([**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* t, uint64\_t n) <br>_Gives the input index of the next block's first sample, and — when a capture is open — closes out the block just finished._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_TLM**](dp__tlm__core_8h.md#define-dp_tlm) (ctx, id, v) `[**dp\_tlm\_emit**](dp__tlm__core_8h.md#function-dp_tlm_emit) ((ctx), (id), (v))`<br>_Probe-site wrapper around_ [_**dp\_tlm\_emit()**_](dp__tlm__core_8h.md#function-dp_tlm_emit) _._ |
| define  | [**DP\_TLM\_COUNT\_SPANS**](dp__tlm__core_8h.md#define-dp_tlm_count_spans)  `64`<br> |
| define  | [**DP\_TLM\_LATCH**](dp__tlm__core_8h.md#define-dp_tlm_latch) (ctx, enable, ...) `[**dp\_tlm\_latch**](dp__tlm__core_8h.md#function-dp_tlm_latch) ((ctx), (enable), (\_\_VA\_ARGS\_\_))`<br>_Probe-site wrapper around_ [_**dp\_tlm\_latch()**_](dp__tlm__core_8h.md#function-dp_tlm_latch) _; see_[_**DP\_TLM()**_](dp__tlm__core_8h.md#define-dp_tlm) _._ |
| define  | [**DP\_TLM\_MAX\_CARRIES**](dp__tlm__core_8h.md#define-dp_tlm_max_carries)  `4`<br> |
| define  | [**DP\_TLM\_MAX\_ENABLES**](dp__tlm__core_8h.md#define-dp_tlm_max_enables)  `128`<br> |
| define  | [**DP\_TLM\_MAX\_PROBES**](dp__tlm__core_8h.md#define-dp_tlm_max_probes)  `512`<br> |
| define  | [**DP\_TLM\_NAME\_MAX**](dp__tlm__core_8h.md#define-dp_tlm_name_max)  `32`<br> |
| define  | [**DP\_TLM\_NO\_STAMP**](dp__tlm__core_8h.md#define-dp_tlm_no_stamp)  `INT64\_MIN`<br> |
| define  | [**DP\_TLM\_REC\_DTYPE\_JSON**](dp__tlm__core_8h.md#define-dp_tlm_rec_dtype_json)  `/* multi line expression */`<br>[_**dp\_tlm\_rec\_t**_](structdp__tlm__rec__t.md) _as a numpy-style dtype, in JSON, for a sidecar._ |
| define  | [**DP\_TLM\_TAKE**](dp__tlm__core_8h.md#define-dp_tlm_take) (count, n) `[**dp\_tlm\_count\_take**](dp__tlm__core_8h.md#function-dp_tlm_count_take) ((count), (n))`<br>_Probe-site wrapper around_ [_**dp\_tlm\_count\_take()**_](dp__tlm__core_8h.md#function-dp_tlm_count_take) _; see_[_**DP\_TLM()**_](dp__tlm__core_8h.md#define-dp_tlm) _._ |
| define  | [**DP\_TLM\_UNPLACED**](dp__tlm__core_8h.md#define-dp_tlm_unplaced)  `UINT64\_MAX`<br>_The_ `n` _of an event that could not be placed on the input._ |

## Detailed Description


A `dp_tlm_t` context lets a hot loop publish named scalar time series (tracking-loop stress, AGC gain, lock metrics, ...) without perturbing the signal path:



* **Detached (the default)**: an instrumented object holds a NULL `dp_tlm_t *`; every probe site is a single pointer load and a predicted-not-taken branch, and only at _event_ rate (per recovered symbol, per gain update) — never per input sample. Consumers who want literal zero can compile with `-DDP_TLM_DISABLE`, which turns the probe-site macros, [**DP\_TLM()**](dp__tlm__core_8h.md#define-dp_tlm), [**DP\_TLM\_LATCH()**](dp__tlm__core_8h.md#define-dp_tlm_latch) and [**DP\_TLM\_TAKE()**](dp__tlm__core_8h.md#define-dp_tlm_take), into nothing.
* **Attached**: each emit is a per-probe decimation check plus one 16-byte record written into a lock-free VM-mirrored SPSC ring ([**buffer/buffer.h**](buffer_8h.md)). The write never blocks and never allocates; on overrun the record is dropped and counted, so a slow (or absent) reader can never stall the DSP thread.




## Drops are preventable, not merely countable



Dropping is the ring's _fallback_, not the intended steady state. Because no probe can emit more than once per input sample, a block of `N` inputs emits at most `dp_tlm_probe_count() * N` records, and an object that holds samples from one block to the next adds those — see [**dp\_tlm\_block\_bound()**](dp__tlm__core_8h.md#function-dp_tlm_block_bound). A ring sized to that bound and drained to empty at every block boundary therefore _cannot_ overflow, which is what [**dp\_tlm\_capture\_open()**](dp__tlm__capture__core_8h.md#function-dp_tlm_capture_open) ([**dp\_tlm\_capture/dp\_tlm\_capture\_core.h**](dp__tlm__capture__core_8h.md)) sets up for you. Prefer a capture to a hand-rolled drain loop: guessing a ring size and hoping the reader keeps up is the failure mode this bound exists to retire.



## Threading contract



The ring is single-producer / single-consumer:



* All objects attached to one context must step on ONE producer thread (true of any doppler pipeline). Use one context per pipeline/thread.
* `dp_tlm_read()` may run concurrently on one consumer thread — that hand-off is the ring's whole design.
* Probe registration (`dp_tlm_probe`, i.e. `obj_set_telemetry`) must complete before the producer starts stepping: the probe table is written unlocked at setup time.





## Times: a sample counter with probe enables



An event is an ENABLE: when it fires, [**dp\_tlm\_latch()**](dp__tlm__core_8h.md#function-dp_tlm_latch) places it on the input and counts it, and every probe registered on it ([**dp\_tlm\_probe\_on()**](dp__tlm__core_8h.md#function-dp_tlm_probe_on)) reports at that place, under that number. Probes on one enable therefore cannot disagree about when it was, and thinned alike they keep the same events.


Where nothing finer is known there is the BLOCK enable, which dp\_tlm\_set\_now() latches with the index of the block's first sample. It is what [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) registers on. If never stamped it stays at 0 and consumers index by record order.



```C++
dp_tlm_t *tlm = dp_tlm_create (1 << 14);
int id = dp_tlm_probe (tlm, "agc.gain_db", 1);
...
DP_TLM (tlm, id, gain_db);            // in the hot loop, per event
...
dp_tlm_rec_t recs[512];
size_t n = dp_tlm_read (tlm, 512, recs, 512);   // on the consumer side
dp_tlm_destroy (tlm);
```
 



    
## Public Types Documentation




### enum dp\_\_tlm\_\_core\_8h\_1a99fb83031ce9923c84392b4e92f956b5 

```C++
enum dp__tlm__core_8h_1a99fb83031ce9923c84392b4e92f956b5 {
    DP_TLM_LAST = 1,
    DP_TLM_MIN = 2,
    DP_TLM_MAX = 4,
    DP_TLM_MEAN = 8
};
```



Samplers of a cadence, one bit each; see [**dp\_tlm\_set\_cadence()**](dp__tlm__core_8h.md#function-dp_tlm_set_cadence). 


        

<hr>



### typedef dp\_tlm\_capture\_t 

```C++
typedef struct dp_tlm_capture dp_tlm_capture_t;
```



Opaque lossless capture ([**dp\_tlm\_capture\_core.h**](dp__tlm__capture__core_8h.md)); see dp\_tlm\_set\_now. 


        

<hr>



### typedef dp\_tlm\_carry\_fn 

_Carries a place on one stream to the stream that feeds it._ 
```C++
typedef dp_tlm_at_t(* dp_tlm_carry_fn) (const void *owner, dp_tlm_at_t at);
```



Registered with [**dp\_tlm\_enable\_carry()**](dp__tlm__core_8h.md#function-dp_tlm_enable_carry) by whoever composes a part, since only the composer knows where the part's input sits on its own. Never called with an unplaced event. Returns one with `unplaced` set when it cannot place this one. 


        

<hr>



### typedef dp\_tlm\_count\_t 

```C++
typedef struct dp_tlm_count dp_tlm_count_t;
```



An attached object's sample count; see [**dp\_tlm\_count()**](structdp__tlm__count.md). 


        

<hr>



### typedef dp\_tlm\_rec\_fits\_slot 

```C++
typedef char dp_tlm_rec_fits_slot[sizeof(dp_tlm_rec_t)==2 *sizeof(uint64_t) ? 1 :-1];
```



Compile-time check that one [**dp\_tlm\_rec\_t**](structdp__tlm__rec__t.md) fills exactly one 16-byte ring slot (a C99-portable static assert: a negative array size fails the build). Never used as a type. 


        

<hr>



### typedef dp\_tlm\_state\_t 

_jm's spelling of_ [_**dp\_tlm\_t**_](dp__tlm__core_8h.md#typedef-dp_tlm_t) _._
```C++
typedef dp_tlm_t dp_tlm_state_t;
```



jm derives an object's state struct as `<component>_state_t` with no override (just-makeit#797), and this type predates jm by years — it is in the signature of every instrumented object's `*_set_telemetry`, so renaming it is not on the table. An alias costs one line and nothing at runtime.


Not a second type: `dp_tlm_t` remains the name to write. This exists so the generated binding compiles, and it goes away when jm#797 lands `state_type`. 


        

<hr>



### typedef dp\_tlm\_t 

_Telemetry context: probe registry + SPSC record ring._ 
```C++
typedef struct dp_tlm dp_tlm_t;
```



Public (not opaque) because the emit path is inline; treat the fields as read-only outside dp\_tlm\_core.c and dp\_tlm\_emit.


`capture` is deliberately LAST: the emit hot path touches `ring`, `probes` and `enables`, and appending here leaves their cache layout untouched. 


        

<hr>



### typedef dp\_tlm\_window\_t 

```C++
typedef struct dp_tlm_window dp_tlm_window_t;
```



What a probe on a cadence keeps between multiples; owned by the context. 


        

<hr>
## Public Functions Documentation




### function dp\_tlm\_avail 

_Records currently readable, without consuming them._ 
```C++
size_t dp_tlm_avail (
    const dp_tlm_t * t
) 
```



The consumer-side head/tail snapshot. Safe to call from the consumer thread while the producer runs: the true count can only GROW after the snapshot, so the value is a lower bound and never over-reports.




**Parameters:**


* `t` Context; NULL returns 0. 



**Returns:**

Records waiting to be read. 





        

<hr>



### function dp\_tlm\_block\_bound 

_Records this context can emit while processing_ `block_samples` _inputs — the number that makes drops preventable._
```C++
size_t dp_tlm_block_bound (
    const dp_tlm_t * t,
    size_t block_samples
) 
```



`probe_count * (block_samples + held)`, and that is a genuine upper bound rather than an estimate: **no probe can emit more than once per input sample it processes**, and an object can process in one block what it held from earlier ones, as many as [**dp\_tlm\_hold()**](dp__tlm__core_8h.md#function-dp_tlm_hold) was told. Verified across every object with a `*_set_telemetry` — the interpolating ones are not counterexamples, because a cascade that produces several outputs from one input collapses them into a single `emitted |=` strobe ([**ratesync\_core.h**](ratesync__core_8h.md), [**mpsk\_receiver\_core.h**](mpsk__receiver__core_8h.md)), so one input yields at most one flush. Each probe belongs to exactly one object, so summing over objects is just the context-wide probe count.


Size a ring to this and drain it to empty every block and the ring cannot overflow — no scheduling assumption, no safety factor. Registering more probes raises the bound, which is why a capture re-checks it at each boundary.




**Parameters:**


* `t` Context. 
* `block_samples` Input samples processed between two drains. 



**Returns:**

The bound, or 0 for a NULL context / zero block / no probes. Saturates at SIZE\_MAX rather than wrapping. 





        

<hr>



### function dp\_tlm\_cadence 

_The cadence whose records a probe carries, and which sampler._ 
```C++
uint64_t dp_tlm_cadence (
    const dp_tlm_t * t,
    int id,
    uint32_t * sampler
) 
```





**Parameters:**


* `t` Context; NULL returns 0. 
* `id` Probe id. 
* `sampler` Receives one of DP\_TLM\_LAST, DP\_TLM\_MIN, DP\_TLM\_MAX and DP\_TLM\_MEAN, or 0; NULL to ignore. 



**Returns:**

Input samples; 0 for a probe that is not on a cadence, or that is on one without last and so writes nothing itself. 





        

<hr>



### function dp\_tlm\_capacity 

_Ring capacity in records._ 
```C++
size_t dp_tlm_capacity (
    const dp_tlm_t * t
) 
```





**Parameters:**


* `t` Context; NULL returns 0. 



**Returns:**

Exactly the size the ring was created (or last resized) with; the page rounding applies to the mapping, not this number. 





        

<hr>



### function dp\_tlm\_count 

_Makes an object's sample count, or starts it over. Setup._ 
```C++
dp_tlm_count_t * dp_tlm_count (
    dp_tlm_t * t,
    const char * prefix,
    uint64_t start
) 
```



An object places its events on the samples IT has taken. The caller may number them otherwise (dp\_tlm\_set\_now()), and may jump: samples were lost, or a recording was entered elsewhere. The count keeps where the two numberings part, so an event is placed on the object's count and only the finished place is renumbered. An event on samples still held from before a jump keeps the numbering they came with.


The last [**DP\_TLM\_COUNT\_SPANS**](dp__tlm__core_8h.md#define-dp_tlm_count_spans) stretches are kept and nothing allocates after this call. An event from before the oldest one kept is unplaced, never given a neighbor's numbering.


One belongs to the OUTERMOST object of a composition, the one the caller attached: two objects on one context can stand at different counts. It registers [**dp\_tlm\_count\_carry()**](dp__tlm__core_8h.md#function-dp_tlm_count_carry) as the last carry on each of its enables, and a part inside it makes no count. Detaching, the object drops its pointer; the context frees the count.


A context has one index, so it serves objects on one input. One that is fed another's output, at another rate, needs a context of its own: on a shared one every block would look like a jump.




**Parameters:**


* `t` Context. 
* `prefix` The object's prefix, as for its probes. Given again, the count is the same one, started over. 
* `start` Samples the object has taken already, if it counts them itself; otherwise 0. 



**Returns:**

The count, valid while `t` lives; or NULL on a NULL argument or an overlong prefix, and the attach is to be refused.



```C++
#include <assert.h>

dp_tlm_t       *tlm = dp_tlm_create (1 << 10);
dp_tlm_count_t *c   = dp_tlm_count (tlm, "agc", 0);
int             en  = dp_tlm_enable (tlm, "agc.update");
int             g   = dp_tlm_probe_on (tlm, "agc.gain_db", 1, en);
dp_tlm_enable_carry (tlm, en, dp_tlm_count_carry, c);

// The caller's side: which input sample the block begins at.
dp_tlm_set_now (tlm, 5000);
// The object's: 1000 samples taken, and an update on the 40th of them.
int64_t own = DP_TLM_TAKE (c, 1000);
DP_TLM_LATCH (tlm, en, (dp_tlm_at_t){ own + 39, 0, 0 });
DP_TLM (tlm, g, -3.0);

dp_tlm_rec_t r;
assert (dp_tlm_read (tlm, 1, &r, 1) == 1 && r.n == 5039);
dp_tlm_destroy (tlm);
```
 


        

<hr>



### function dp\_tlm\_count\_carry 

_Renumbers a place on the object's own count as the caller does._ 
```C++
dp_tlm_at_t dp_tlm_count_carry (
    const void * count,
    dp_tlm_at_t at
) 
```



A [**dp\_tlm\_carry\_fn**](dp__tlm__core_8h.md#typedef-dp_tlm_carry_fn), to be registered as it is.




**Parameters:**


* `count` The [**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t). 
* `at` A place on the object's own count. 



**Returns:**

The same place in the caller's numbering, or unplaced if the stretch it lies in has been forgotten. 





        

<hr>



### function dp\_tlm\_count\_renumber\_ 

_Takes the caller's new index for the block that begins where the count stands; the seldom part of_ [_**dp\_tlm\_count\_take()**_](dp__tlm__core_8h.md#function-dp_tlm_count_take) _, and internal to it._
```C++
void dp_tlm_count_renumber_ (
    dp_tlm_count_t * c
) 
```





**Parameters:**


* `c` Count. 




        

<hr>



### function dp\_tlm\_count\_restart 

_Starts a count over at_ `start` _, forgetting every jump._
```C++
void dp_tlm_count_restart (
    dp_tlm_count_t * c,
    uint64_t start
) 
```



For a reset and a restored state, where the object's own count was set anew. An index the caller gave for a block already taken is not used again.




**Parameters:**


* `c` Count; NULL, for an object nobody watches, is a no-op. 
* `start` As for [**dp\_tlm\_count()**](structdp__tlm__count.md). 




        

<hr>



### function dp\_tlm\_count\_take 

_Takes a block: numbers it, and counts its samples._ 
```C++
JM_FORCEINLINE int64_t dp_tlm_count_take (
    dp_tlm_count_t * c,
    size_t n
) 
```



Call it once a block, before the block's first event, with the samples the object WILL take and not those it was offered: samples that are refused come again, under their own index, and are counted then.


An index given by dp\_tlm\_set\_now() since the last block numbers this one; without a new index the count runs on. One that is where the count stands already changes nothing, so the blocks' sizes leave no trace.




**Parameters:**


* `c` Count; NULL, for an object nobody watches, is one branch. 
* `n` Samples taken in this block. 



**Returns:**

The object's own count of the block's first sample, for placing the block's events; 0 with a NULL `c`. 





        

<hr>



### function dp\_tlm\_create 

_Creates a telemetry context with a ring of_ `ring_records` _slots._
```C++
dp_tlm_t * dp_tlm_create (
    size_t ring_records
) 
```





**Parameters:**


* `ring_records` Ring capacity in records: any size from 1 up, and [**dp\_tlm\_capacity()**](dp__tlm__core_8h.md#function-dp_tlm_capacity) is exactly this number ([**buffer.h**](buffer_8h.md) rounds the MAPPING behind it, not the capacity). 



**Returns:**

New context, or NULL on a size of 0 / allocation failure. 





        

<hr>



### function dp\_tlm\_demux 

_Splits_ `recs` _into per-probe value (and sample-index) buffers._
```C++
void dp_tlm_demux (
    const dp_tlm_rec_t * recs,
    size_t n,
    float *const * values,
    uint64_t *const * index,
    const size_t * caps,
    size_t nbuf
) 
```



Fill half of the demux, also ONE pass: every record is placed on the visit that reads it, so the whole split is O(n) rather than O(n \* probes) — the reason this is not just a filter called once per probe.


`values` and `index` are arrays of `nbuf` destination pointers indexed by probe id, exactly as [**dp\_tlm\_demux\_counts()**](dp__tlm__core_8h.md#function-dp_tlm_demux_counts) indexes `counts`, so the counting pass sizes the buffers this pass fills. A NULL entry in either table skips that probe's component; `index` may itself be NULL when only the values are wanted. Writes stop at each probe's capacity, so a buffer sized from a stale count truncates rather than overruns. An event without a place keeps its mark here, [**DP\_TLM\_UNPLACED**](dp__tlm__core_8h.md#define-dp_tlm_unplaced); take those out first with [**dp\_tlm\_placed()**](dp__tlm__core_8h.md#function-dp_tlm_placed) where `index` is used as a time.




**Parameters:**


* `recs` Records to split; borrowed, only read. 
* `n` Records in `recs`. 
* `values` Per-probe `float` destinations, indexed by id; may be NULL. 
* `index` Per-probe `uint64_t` sample-index destinations; may be NULL. 
* `caps` Per-probe capacities in records, indexed by id. 
* `nbuf` Entries in `values`, `index` and `caps`.


```C++
float v0[2], v1[1];
uint64_t n0[2], n1[1];
float *values[2]    = { v0, v1 };
uint64_t *index[2]  = { n0, n1 };
size_t caps[2]      = { 2, 1 };
dp_tlm_demux (recs, 3, values, index, caps, 2);
// v0 == { 1.0f, 3.0f }, n0 == { 0, 2 }, v1 == { 2.0f }, n1 == { 1 }
```
 


        

<hr>



### function dp\_tlm\_demux\_counts 

_Counts each probe's records in_ `recs` _, in ONE pass._
```C++
void dp_tlm_demux_counts (
    const dp_tlm_rec_t * recs,
    size_t n,
    size_t * counts,
    size_t ncounts
) 
```



Sizing half of the demux. Probe ids are registry slots ([**dp\_tlm\_probe\_id\_at()**](dp__tlm__core_8h.md#function-dp_tlm_probe_id_at)), so `counts` is indexed directly by id and needs no map: `counts[id]` is that probe's record count. Ids at or beyond `ncounts` are skipped rather than treated as an error — a caller sizing from [**dp\_tlm\_probe\_count()**](dp__tlm__core_8h.md#function-dp_tlm_probe_count) is asking about the probes it knows, and a blob from another context may legitimately carry more.


Takes a plain array, not a context, so it serves [**dp\_tlm\_read()**](dp__tlm__core_8h.md#function-dp_tlm_read)'s output, [**dp\_tlm\_capture\_records()**](dp__tlm__capture__core_8h.md#function-dp_tlm_capture_records), and a `.tlm16` file read straight off disk.




**Parameters:**


* `recs` Records to scan; may be NULL when `n` is 0. 
* `n` Records in `recs`. 
* `counts` Destination, zeroed by this call, indexed by probe id. 
* `ncounts` Entries in `counts`.


```C++
dp_tlm_rec_t recs[3] = { { 0, 1.0f, 0, 0 },
                         { 1, 2.0f, 1, 0 },
                         { 2, 3.0f, 0, 0 } };
size_t counts[2];
dp_tlm_demux_counts (recs, 3, counts, 2);
// counts[0] == 2, counts[1] == 1
```
 


        

<hr>



### function dp\_tlm\_destroy 

_Destroys a context and its ring. NULL-safe._ 
```C++
void dp_tlm_destroy (
    dp_tlm_t * t
) 
```



Detach every object (and close any capture) first: attached objects keep a borrowed pointer to `t`.




**Parameters:**


* `t` Context from [**dp\_tlm\_create()**](dp__tlm__core_8h.md#function-dp_tlm_create), or NULL. 




        

<hr>



### function dp\_tlm\_dropped 

_Total records dropped on ring overrun._ 
```C++
uint64_t dp_tlm_dropped (
    const dp_tlm_t * t
) 
```



Monotonic for the life of the context: [**dp\_tlm\_resize()**](dp__tlm__core_8h.md#function-dp_tlm_resize) carries the count into the ring it swaps in.




**Parameters:**


* `t` Context; NULL returns 0. 



**Returns:**

Records refused by a full ring since the context was created. 





        

<hr>



### function dp\_tlm\_emit 

_Records one scalar for probe_ `id` _. The hot-path primitive._
```C++
JM_FORCEINLINE void dp_tlm_emit (
    dp_tlm_t * t,
    int32_t id,
    double v
) 
```



Detached (`t` NULL) this is one branch — the entire disabled cost. Attached: write one 16-byte record (value narrowed to float) at the place its enable was last latched, if that event is one the probe keeps. Never blocks, never allocates; on ring overrun the record is dropped and counted.


`id` must come from a successful [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) on this context — an object's set\_telemetry fails the whole attach otherwise.


The bound checked here is the ARRAY's, not the registry's. `probes` is a fixed DP\_TLM\_MAX\_PROBES array, so the unguarded indexing this used to do turned any out-of-range id into an out-of-bounds write — reachable from a language binding, where the id is whatever the caller passed, and `Telemetry.emit(1000000, 1.0)` segfaulted the interpreter. Comparing against the compile-time constant (unsigned, so a negative id fails it too) needs no memory and measures free. Comparing against `n_probes` instead would also reject an in-range-but-unregistered id, but it loads a field on the early-return path and cost ~16% of the decimated case (bench\_telemetry\_core, ABBA-interleaved) — so _that_ check belongs at the binding boundary, where the id is untrusted, not in the hot loop, where the caller holds an id [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) gave it.




**Parameters:**


* `t` Context; NULL is a no-op (the detached case). 
* `id` Probe id from [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) on THIS context. 
* `v` The scalar, narrowed to float by the ring record.

The Python face binds [**dp\_tlm\_emit\_checked()**](dp__tlm__core_8h.md#function-dp_tlm_emit_checked) instead, which additionally refuses an id the registry never issued — see its docs for why the hot path does not.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> pid = tlm.probe("rx.snr_db")
>>> tlm.emit(pid, 12.5)
>>> float(tlm.read()[0]["value"])
12.5

An id the registry never issued is refused, not written:

>>> tlm.emit(pid + 1, 1.0)
Traceback (most recent call last):
ValueError: emit failed (rc=-4)
```
 


        

<hr>



### function dp\_tlm\_emit\_checked 

_Validating_ [_**dp\_tlm\_emit()**_](dp__tlm__core_8h.md#function-dp_tlm_emit) _: refuses an id the registry never issued._
```C++
int dp_tlm_emit_checked (
    dp_tlm_t * t,
    int32_t id,
    double v
) 
```



The out-of-line twin of the inline hot-path emit, for callers whose id did not come from [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) on this context — in practice, a language binding, where the id is whatever the caller passed. [**dp\_tlm\_emit()**](dp__tlm__core_8h.md#function-dp_tlm_emit) checks only the ARRAY bound (see its docs: checking `n_probes` there costs ~16% of the decimated path), so an in-range but unregistered id reaches it and emits a record against a probe nobody registered. Here that is an error.


C hot loops keep calling [**dp\_tlm\_emit()**](dp__tlm__core_8h.md#function-dp_tlm_emit) directly and pay nothing for this.




**Parameters:**


* `t` Context. NULL is rejected. 
* `id` Probe id from [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) on THIS context. 
* `v` The scalar, narrowed to float by the ring record. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL context or an id outside the registry.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> pid = tlm.probe("rx.snr_db")
>>> tlm.emit(pid, 12.5)
>>> float(tlm.read()[0]["value"])
12.5

An id the registry never issued is refused, not written:

>>> tlm.emit(pid + 1, 1.0)
Traceback (most recent call last):
ValueError: emit failed (rc=-4)
```
 


        

<hr>



### function dp\_tlm\_emitted 

_Records written for probe_ `id` _(post-decimation, post-drop)._
```C++
uint64_t dp_tlm_emitted (
    const dp_tlm_t * t,
    int id
) 
```



Reconcile against [**dp\_tlm\_dropped()**](dp__tlm__core_8h.md#function-dp_tlm_dropped) to account for losses: what a probe emitted is what reached the ring, not what the call sites offered it.




**Parameters:**


* `t` Context. 
* `id` Probe id from [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe). 



**Returns:**

Records written for that probe, 0 for an unknown id.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> eid = tlm.probe("sync.e", decim=2)
>>> for i in range(4):
...     tlm.emit(eid, i / 10)
>>> tlm.emitted(eid)            # decim=2: half the events
2
>>> tlm.dropped
0
```
 


        

<hr>



### function dp\_tlm\_enable 

_Registers an enable: an event that probes can report on. Setup._ 
```C++
int dp_tlm_enable (
    dp_tlm_t * t,
    const char * name
) 
```



The name is the object's to choose, under its prefix as its probes' are ("rx.epoch", "agc.update"): the library holds no list of events. Idempotent by name, because an object that rebuilds its parts attaches them again in mid-run: the id and the event count stay, and the carries and the delay are cleared for the caller to give again, so a second attach does not run them twice. [**dp\_tlm\_enable\_restart()**](dp__tlm__core_8h.md#function-dp_tlm_enable_restart) is what starts the count over.


Until its first [**dp\_tlm\_latch()**](dp__tlm__core_8h.md#function-dp_tlm_latch) an enable has no place, and what its probes report is unplaced ([**DP\_TLM\_UNPLACED**](dp__tlm__core_8h.md#define-dp_tlm_unplaced)).




**Parameters:**


* `t` Context. 
* `name` Enable name; shorter than [**DP\_TLM\_NAME\_MAX**](dp__tlm__core_8h.md#define-dp_tlm_name_max). "block" is taken: every context has that one, as id 0. 



**Returns:**

Enable id (&gt; 0), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL argument, an overlong name, "block", or a full table.



```C++
#include <assert.h>

dp_tlm_t *tlm = dp_tlm_create (1 << 10);
int       en  = dp_tlm_enable (tlm, "rx.epoch");
int       e   = dp_tlm_probe_on (tlm, "rx.code.e", 1, en);
int       f   = dp_tlm_probe_on (tlm, "rx.car.freq", 1, en);

// A period closed on input sample 2750.
dp_tlm_latch (tlm, en, (dp_tlm_at_t){ 2750, 0, 0 });
dp_tlm_emit (tlm, e, 0.01);
dp_tlm_emit (tlm, f, 1e-6);

dp_tlm_rec_t r[2];
assert (dp_tlm_read (tlm, 0, r, 2) == 2);
assert (r[0].n == 2750 && r[1].n == 2750);
dp_tlm_destroy (tlm);
```
 


        

<hr>



### function dp\_tlm\_enable\_carry 

_Adds a carry to an enable: one step from its part to the input._ 
```C++
int dp_tlm_enable_carry (
    dp_tlm_t * t,
    int enable,
    dp_tlm_carry_fn fn,
    const void * owner
) 
```



Carries run in the order they were added, so the part's composer adds its own first and that one's composer the next. With none, the place given to [**dp\_tlm\_latch()**](dp__tlm__core_8h.md#function-dp_tlm_latch) is the input's.




**Parameters:**


* `t` Context. 
* `enable` Enable from [**dp\_tlm\_enable()**](dp__tlm__core_8h.md#function-dp_tlm_enable). 
* `fn` The carry. 
* `owner` Passed back to `fn`; borrowed, and followed only inside [**dp\_tlm\_latch()**](dp__tlm__core_8h.md#function-dp_tlm_latch), so it must live while the part can latch. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL `t` or `fn`, the block's or an unknown enable, or more than [**DP\_TLM\_MAX\_CARRIES**](dp__tlm__core_8h.md#define-dp_tlm_max_carries). 





        

<hr>



### function dp\_tlm\_enable\_delay 

_States an enable's pipeline delay, for a capture's sidecar._ 
```C++
int dp_tlm_enable_delay (
    dp_tlm_t * t,
    int enable,
    double samples
) 
```



How far before the enable the center of the samples it reports on lies: a constant of the filters between them. It is written down and never applied, since the enable's own time is exact without it.




**Parameters:**


* `t` Context. 
* `enable` Enable from [**dp\_tlm\_enable()**](dp__tlm__core_8h.md#function-dp_tlm_enable). 
* `samples` Delay in input samples; finite. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL `t`, the block's or an unknown enable, or a delay that is not finite. 





        

<hr>



### function dp\_tlm\_enable\_restart 

_Starts an enable's events over: the next one is number_ `first` _._
```C++
int dp_tlm_enable_restart (
    dp_tlm_t * t,
    int enable,
    uint64_t first
) 
```



For a new attach, a reset and a restored state. Until that next event the enable has no place.




**Parameters:**


* `t` Context. 
* `enable` Enable from [**dp\_tlm\_enable()**](dp__tlm__core_8h.md#function-dp_tlm_enable). 
* `first` 0, or how many events a restored object reports without a record before its first new one. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL `t`, the block's or an unknown enable. 





        

<hr>



### function dp\_tlm\_flush 

_Writes the windows that are complete but still open._ 
```C++
void dp_tlm_flush (
    dp_tlm_t * t
) 
```



A probe on a cadence writes a window at the first event past it, so the last one of a run is still open when the run ends. This writes each whose multiple the input has reached: a sample dp\_tlm\_set\_now() has named, or one taken since by the object that places the probe's event, or for a probe that none does, by any. A multiple still ahead stays open.


Closing a capture does it for you. Call it yourself, between blocks and from the thread that steps, before the last read of a bare ring.




**Parameters:**


* `t` Context; NULL is a no-op.


```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> pid = tlm.probe("agc.gain_db")
>>> tlm.set_cadence("agc", 1000)
>>> tlm.set_now(700)
>>> tlm.emit(pid, 1.5)
>>> tlm.set_now(1100)
>>> len(tlm.read())                # no event past 1000 yet
0
>>> tlm.flush()
>>> tlm.read()["n"].tolist()
[1000]
```
 


        

<hr>



### function dp\_tlm\_hold 

_An object states the most input samples it holds, as it attaches._ 
```C++
void dp_tlm_hold (
    dp_tlm_t * t,
    size_t samples
) 
```



A receiver works in whole code periods, so a block of one sample can complete a period held from earlier blocks, and one that runs samples again reports them again. [**dp\_tlm\_block\_bound()**](dp__tlm__core_8h.md#function-dp_tlm_block_bound) counts these with the block, so a capture's ring has room for what they report.


The largest value stated holds, and a smaller one changes nothing: the bound is already counted over every probe of the context.




**Parameters:**


* `t` Context; NULL is a no-op. 
* `samples` Most samples processed in a block beyond the block's own. 




        

<hr>



### function dp\_tlm\_is\_sampler\_ 

_Whether a probe is a cadence's sampler's own. Internal._ 
```C++
int dp_tlm_is_sampler_ (
    const dp_tlm_t * t,
    int id
) 
```





**Parameters:**


* `t` Context. 
* `id` A registered probe. 



**Returns:**

1 while a cadence reports under the probe's name, else 0. 





        

<hr>



### function dp\_tlm\_latch 

_An enable fired: count the event and place it on the input._ 
```C++
JM_FORCEINLINE void dp_tlm_latch (
    dp_tlm_t * t,
    int32_t enable,
    dp_tlm_at_t at
) 
```



Call it where the event happens and before the emits that report it. An enable holds ONE event, so of several found in one block each one's probes have to emit before the next is latched. `at` is where it fell on the part's own input; the enable's carries take it from there to the input clock, and the record gets the whole sample it ends up in.


An event given as unplaced, or that a carry could not place, is still counted and its probes still report; no later carry runs, and its records are unplaced. So are those of one that ends before the input's sample 0, which a record cannot hold.


Detached (`t` NULL) this is one branch, as [**dp\_tlm\_emit()**](dp__tlm__core_8h.md#function-dp_tlm_emit) is. Attached it calls the carries, so like an emit it belongs in an out-of-line flush and not in a per-sample step.




**Parameters:**


* `t` Context; NULL is a no-op. 
* `enable` Enable from [**dp\_tlm\_enable()**](dp__tlm__core_8h.md#function-dp_tlm_enable) on THIS context. Out of range, and the block's, are no-ops. 
* `at` The event's place on the part's own input. 




        

<hr>



### function dp\_tlm\_name\_join 

_Builds a probe name_ `"<prefix>.<suffix>"` _into a fixed buffer, or refuses if it would not fit._
```C++
int dp_tlm_name_join (
    char name,
    const char * prefix,
    const char * suffix
) 
```



Every instrumented object names its probes the same way: the caller's prefix, a dot, and a short per-probe suffix (`"agc" + "." + "gain_db"`). The buffer those names live in is only [**DP\_TLM\_NAME\_MAX**](dp__tlm__core_8h.md#define-dp_tlm_name_max) bytes, and a prefix chosen by a caller can be arbitrarily long. A bare `snprintf` into that buffer truncates silently: the probe is then registered under a name that is a prefix of the one asked for, and two probes whose names differed only past the cut collapse onto one registry entry while the attach still reports success. This helper is the one place that join happens, and it turns that truncation into a refusal the caller can see.


Callers should build every name an attach needs with this helper _before_ the first [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) call, so a refusal leaves the registry exactly as it was.




**Parameters:**


* `name` Output buffer of [**DP\_TLM\_NAME\_MAX**](dp__tlm__core_8h.md#define-dp_tlm_name_max) bytes. Holds the joined name, NUL-terminated, on success. On refusal its contents are unspecified and must not be registered. 
* `prefix` Caller's prefix (the object's name for its probes). 
* `suffix` Per-probe suffix; may itself contain dots, e.g. `"car.lock"`. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok) when the joined name fits with its NUL, or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL argument or when the result would be truncated.



```C++
#include <assert.h>

dp_tlm_t *tlm = dp_tlm_create (1 << 10);
assert (tlm != NULL);

char name[DP_TLM_NAME_MAX];
assert (dp_tlm_name_join (name, "agc", "gain_db") == DP_OK);
assert (strcmp (name, "agc.gain_db") == 0);
assert (dp_tlm_probe (tlm, name, 1) >= 0);   // registers "agc.gain_db"

// A 31-character prefix leaves no room for ".gain_db": refused, and
// `too_long` is not to be registered.
char too_long[DP_TLM_NAME_MAX];
assert (dp_tlm_name_join (too_long, "abcdefghijklmnopqrstuvwxyz12345",
                          "gain_db") == DP_ERR_INVALID);

dp_tlm_destroy (tlm);
```
 


        

<hr>



### function dp\_tlm\_name\_under 

_Whether_ `name` _is_`prefix` _, or stands under it._
```C++
int dp_tlm_name_under (
    const char * name,
    const char * prefix
) 
```



"rx.code.e" is under "rx" and "rx.code", and not under "rx.co".




**Parameters:**


* `name` A probe's name. 
* `prefix` A name or prefix. 



**Returns:**

Non-zero if so. 





        

<hr>



### function dp\_tlm\_placed 

_Takes out the records of events that have no place on the input._ 
```C++
size_t dp_tlm_placed (
    const dp_tlm_rec_t * recs,
    size_t n,
    dp_tlm_rec_t * out
) 
```



What a reader does before it uses `n` as a time or an index: the records whose `n` is [**DP\_TLM\_UNPLACED**](dp__tlm__core_8h.md#define-dp_tlm_unplaced) go, the others stay as they are and in their order. `n` less the return value is how many were left out.




**Parameters:**


* `recs` Records; may be NULL when `n` is 0. 
* `n` Records in `recs`. 
* `out` Receives those with a place, room for `n`; may be `recs` itself, or NULL to count only. 



**Returns:**

Records with a place.



```C++
#include <assert.h>

dp_tlm_rec_t recs[3] = { { 1000, 1.0f, 0, 0 },
                         { DP_TLM_UNPLACED, 2.0f, 0, 0 },
                         { 3000, 3.0f, 0, 0 } };
assert (dp_tlm_placed (recs, 3, recs) == 2);
assert (recs[0].n == 1000 && recs[1].n == 3000);
```
 


        

<hr>



### function dp\_tlm\_probe 

_Registers (or re-registers) a named probe. Setup path, not hot._ 
```C++
int dp_tlm_probe (
    dp_tlm_t * t,
    const char * name,
    uint32_t decim
) 
```



Idempotent by name: registering an existing name returns its id and updates `decim` (re-attach after a reset keeps ids stable). The decimation phase is primed so the FIRST event after registration emits.


The probe reports on the block enable, for a value nothing places finer than its block; [**dp\_tlm\_probe\_on()**](dp__tlm__core_8h.md#function-dp_tlm_probe_on) registers one on an event. Such a probe can report many times in one block, so it is thinned by its own reports. It is the only one that is.


A cadence the name was given ([**dp\_tlm\_set\_cadence()**](dp__tlm__core_8h.md#function-dp_tlm_set_cadence)) stays and goes before `decim`, so an object that attaches its parts again in mid-run does not undo what the caller asked for.




**Parameters:**


* `t` Context. 
* `name` Probe name, e.g. "agc.gain\_db". Must be shorter than DP\_TLM\_NAME\_MAX. 
* `decim` Emit every decim-th event; &gt;= 1. 



**Returns:**

Probe id (&gt;= 0), or DP\_ERR\_INVALID on NULL/overlong name, decim == 0, a full table, or a name a cadence's sampler reports under ([**dp\_tlm\_set\_cadence()**](dp__tlm__core_8h.md#function-dp_tlm_set_cadence)).



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> tlm.probe("sync.e", decim=4)
0
>>> tlm.probe("sync.e")     # same name: same id, decim retuned
0
>>> tlm.probe_count
1
```
 


        

<hr>



### function dp\_tlm\_probe\_count 

_Number of registered probes._ 
```C++
size_t dp_tlm_probe_count (
    const dp_tlm_t * t
) 
```





**Parameters:**


* `t` Context; NULL returns 0. 



**Returns:**

Probes registered so far (at most DP\_TLM\_MAX\_PROBES). 





        

<hr>



### function dp\_tlm\_probe\_id 

_Looks up a probe id by name;_ [_**DP\_ERR\_INVALID**_](clib__common_8h.md#define-dp_err_invalid) _if unknown._
```C++
int dp_tlm_probe_id (
    const dp_tlm_t * t,
    const char * name
) 
```





**Parameters:**


* `t` Context. 
* `name` Probe name as passed to [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe). 



**Returns:**

Probe id (&gt;= 0), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) if no such probe.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> _ = tlm.probe("agc.gain_db")
>>> tlm.probe_id("agc.gain_db")
0
>>> tlm.probe_id("never.registered")
Traceback (most recent call last):
KeyError: 'no probe by that name (rc=-4)'
```
 


        

<hr>



### function dp\_tlm\_probe\_id\_at 

_Probe id at registry slot_ `i` _. Always_`i` _— ids ARE slots._
```C++
int dp_tlm_probe_id_at (
    const dp_tlm_t * t,
    size_t i
) 
```



Exists so a `{name: id}` mapping can be built from the plain-C triple (dp\_tlm\_probe\_count, dp\_tlm\_probe\_name, this) without the caller needing to know that the identity holds.




**Parameters:**


* `t` Context. 
* `i` Registry slot, 0 .. [**dp\_tlm\_probe\_count()**](dp__tlm__core_8h.md#function-dp_tlm_probe_count) - 1. 



**Returns:**

`i`, or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) for a NULL context or an unused slot. 





        

<hr>



### function dp\_tlm\_probe\_name 

_Probe name for_ `id` _, or NULL if out of range._
```C++
const char * dp_tlm_probe_name (
    const dp_tlm_t * t,
    int id
) 
```





**Parameters:**


* `t` Context; NULL returns NULL. 
* `id` Probe id, 0 .. [**dp\_tlm\_probe\_count()**](dp__tlm__core_8h.md#function-dp_tlm_probe_count) - 1. 



**Returns:**

The registered name, owned by the context and valid while it lives; NULL for a NULL context or an unregistered id. 





        

<hr>



### function dp\_tlm\_probe\_on 

_Registers a probe on an enable._ [_**dp\_tlm\_probe()**_](dp__tlm__core_8h.md#function-dp_tlm_probe) _in all else._
```C++
int dp_tlm_probe_on (
    dp_tlm_t * t,
    const char * name,
    uint32_t decim,
    int enable
) 
```



Thinned by the EVENT's number: `decim = N` keeps an event whose number divides by N. Probes thinned alike on one enable therefore keep the same events, also when one of them is silent for a while.




**Parameters:**


* `t` Context. 
* `name` Probe name; shorter than [**DP\_TLM\_NAME\_MAX**](dp__tlm__core_8h.md#define-dp_tlm_name_max). 
* `decim` Keep every decim-th event; &gt;= 1. 
* `enable` Enable from [**dp\_tlm\_enable()**](dp__tlm__core_8h.md#function-dp_tlm_enable), or 0 for the block's. 



**Returns:**

Probe id (&gt;= 0), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) as for [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe), or on an `enable` this context never issued. 





        

<hr>



### function dp\_tlm\_read 

_Drains records into_ `out` _. Non-blocking._
```C++
size_t dp_tlm_read (
    dp_tlm_t * t,
    size_t n,
    dp_tlm_rec_t * out,
    size_t max_out
) 
```



Consumer side of the SPSC ring: safe to call from a different thread than the producer. Returns immediately with whatever is available (possibly 0) — never spins.




**Parameters:**


* `t` Context. 
* `n` Records wanted; 0 means "everything available". 
* `out` Destination. 
* `max_out` Capacity of `out`, in records.

`n` and `max_out` are separate because the binding allocates `out` from [**dp\_tlm\_read\_max\_out()**](dp__tlm__core_8h.md#function-dp_tlm_read_max_out) and then resizes to what came back — so the request and the buffer are genuinely two numbers, and the read is clamped to the smaller.




**Returns:**

Number of records copied out.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> eid = tlm.probe("sync.e")
>>> for i in range(5):
...     tlm.emit(eid, i / 10)
>>> recs = tlm.read(2)          # take two
>>> recs.shape, recs.dtype.names
((2,), ('n', 'value', 'probe', 'flags'))
>>> tlm.read().shape            # 0 means "everything left"
(3,)
>>> tlm.read().shape            # drained
(0,)
```
 


        

<hr>



### function dp\_tlm\_read\_max\_out 

_Upper bound on what_ [_**dp\_tlm\_read()**_](dp__tlm__core_8h.md#function-dp_tlm_read) _can return right now._
```C++
size_t dp_tlm_read_max_out (
    dp_tlm_t * t
) 
```



Simply the available count: a caller sizing a destination cannot know the request will be smaller, and jm's generated binding allocates this much, reads, then resizes to what actually came back.




**Parameters:**


* `t` Context; NULL returns 0. 



**Returns:**

[**dp\_tlm\_avail()**](dp__tlm__core_8h.md#function-dp_tlm_avail): records readable now. 





        

<hr>



### function dp\_tlm\_read\_placed 

_Drains as_ [_**dp\_tlm\_read()**_](dp__tlm__core_8h.md#function-dp_tlm_read) _does, without the events that have no place._
```C++
size_t dp_tlm_read_placed (
    dp_tlm_t * t,
    size_t n,
    dp_tlm_rec_t * out,
    size_t max_out
) 
```



They are counted in [**dp\_tlm\_unplaced()**](dp__tlm__core_8h.md#function-dp_tlm_unplaced), not dropped in silence.




**Parameters:**


* `t` Context. 
* `n` Records to drain, 0 for all, those left out included. 
* `out` Destination, `max_out` records. 
* `max_out` Capacity of `out`, in records. 



**Returns:**

Records in `out`. 





        

<hr>



### function dp\_tlm\_resize 

_Replaces the ring with one holding at least_ `records` _._
```C++
int dp_tlm_resize (
    dp_tlm_t * t,
    size_t records
) 
```



The new ring holds exactly `records`. A no-op returning [**DP\_OK**](clib__common_8h.md#define-dp_ok) when the ring is already big enough, so it is cheap to call speculatively at every boundary.




**Warning:**

**Destroys whatever the ring holds** and is unsynchronised with the producer. Legal only where the producer is quiescent AND the ring has been drained — i.e. a block boundary. [**dp\_tlm\_capture\_block()**](dp__tlm__capture__core_8h.md#function-dp_tlm_capture_block) is the only caller that needs it; call it yourself only if you own the same guarantee.


The overrun counter is carried into the new ring, so [**dp\_tlm\_dropped()**](dp__tlm__core_8h.md#function-dp_tlm_dropped) stays monotonic for the life of the context across a resize.




**Parameters:**


* `t` Context. 
* `records` Minimum capacity wanted, in records. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on NULL / allocation failure (in which case the existing ring is left intact). 





        

<hr>



### function dp\_tlm\_sample\_ 

_One report of a probe on a cadence; internal to_ [_**dp\_tlm\_emit()**_](dp__tlm__core_8h.md#function-dp_tlm_emit) _._
```C++
void dp_tlm_sample_ (
    dp_tlm_t * t,
    dp_tlm_probe_t * p,
    uint64_t n,
    float v
) 
```



A call, so that a probe without a cadence, inlined at every probe site, stays small.




**Parameters:**


* `t` Context. 
* `p` The probe. 
* `n` Input sample of its event, or [**DP\_TLM\_UNPLACED**](dp__tlm__core_8h.md#define-dp_tlm_unplaced). 
* `v` Its value. 




        

<hr>



### function dp\_tlm\_set\_cadence 

_Puts probes on a cadence in input samples, by name or prefix._ 
```C++
int dp_tlm_set_cadence (
    dp_tlm_t * t,
    const char * name,
    uint64_t samples,
    const char * sampler
) 
```



On a cadence of `N` every record has a multiple of `N` as its `n`, on the caller's own index, whatever event the probe is on. So probes of different events, one a code period and one a symbol, share their rows.


What is recorded is the sampler's choice, over the window of the events after the multiple before, up to and on this one:



* **last** (the default): the latest value, as if a register were read right after sample `n`. No record at a multiple means that there was no event since, and the register still holds the value before.
* **min**, **max**, **mean**: over the values of the window's events. A window without an event has no record. The mean is over events, not over samples; it says nothing of a state, or of a phase that wraps. A NaN makes the mean NaN; min and max pass over it.




A row is exact for a probe on an event its object places ([**dp\_tlm\_probe\_on()**](dp__tlm__core_8h.md#function-dp_tlm_probe_on)). A probe on the block ([**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe)) reports all it has at the block's first sample, so its row holds the last value of a whole block, up to a block later than `n`, and there are no more rows than blocks. Shorter blocks give finer rows.


last keeps the probe's name. Each other sampler asked for gets a probe of its own, on the same enable: "rx.code.e.min", ".max", ".mean". If last is not asked for, the probe itself writes nothing until its cadence ends.


A window is written at the first event past it, one record for each sampler however many multiples went by, and by [**dp\_tlm\_flush()**](dp__tlm__core_8h.md#function-dp_tlm_flush). An event without a place is left out and moves nothing. An index that goes back, as when a recording is played again, drops the window that was open.


Call it after the attach that registers the probes, from the thread that steps them: any object's probes take one, and the object does not know. It lasts until [**dp\_tlm\_set\_decim()**](dp__tlm__core_8h.md#function-dp_tlm_set_decim) or a `samples` of 0, also if the object is attached again. Setting one again replaces it and drops an open window.




**Parameters:**


* `t` Context. 
* `name` A probe ("rx.code.e"), or a prefix ("rx.code", "rx") for every probe registered under it so far. 
* `samples` Input samples, &gt;= 1; or 0 to go back to the decimation. 
* `sampler` One or more of "last", "min", "max" and "mean", with commas between: "min,max". NULL is "last". 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) with nothing changed on NULL, a `name` no probe has or a sampler's own, an unknown `sampler`, or a sampler's name that does not fit or that an object's probe has.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> pid = tlm.probe("agc.gain_db")
>>> tlm.set_cadence("agc", 1000)
>>> for n in range(0, 3000, 300):
...     tlm.set_now(n)
...     tlm.emit(pid, float(n))
>>> [(int(r["n"]), float(r["value"])) for r in tlm.read()]
[(0, 0.0), (1000, 900.0), (2000, 1800.0)]
>>> tlm.set_cadence("agc.gain_db", 1000, "min,max")
>>> list(tlm.probe_names)
['agc.gain_db', 'agc.gain_db.min', 'agc.gain_db.max']
>>> tlm.set_cadence("typo", 1000)
Traceback (most recent call last):
ValueError: set_cadence failed (rc=-4)
```
 


        

<hr>



### function dp\_tlm\_set\_decim 

_Retunes an EXISTING probe's decimation, by name._ 
```C++
int dp_tlm_set_decim (
    dp_tlm_t * t,
    const char * name,
    uint32_t decim
) 
```



Distinct from [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe), which registers on a miss: this refuses an unknown name rather than quietly creating a probe nothing emits to, which is what a typo in a retune call deserves. A cadence on the probe ([**dp\_tlm\_set\_cadence()**](dp__tlm__core_8h.md#function-dp_tlm_set_cadence)) ends: a probe is thinned one way or the other.




**Parameters:**


* `t` Context. 
* `name` Name of an ALREADY registered probe. 
* `decim` Emit every decim-th event; &gt;= 1. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on NULL, an unknown name or a sampler's own, or `decim` == 0.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> _ = tlm.probe("sync.e", decim=1)
>>> tlm.set_decim("sync.e", 8)      # retune the existing probe
>>> tlm.set_decim("typo.e", 8)      # refused, not silently created
Traceback (most recent call last):
ValueError: set_decim failed (rc=-4)
```
 


        

<hr>



### function dp\_tlm\_stamps 

_Each record's timestamp, on the clock that stamped the blocks._ 
```C++
int dp_tlm_stamps (
    const dp_tlm_rec_t * recs,
    size_t n,
    const uint64_t * index,
    const int64_t * ns,
    size_t n_blocks,
    double fs,
    int64_t * out
) 
```



An event converts through the block that holds it, so a sample clock off its nominal rate is off by that much of one block and not of the run. It is done in whole nanoseconds: a double holding a Unix time is good to 256 ns.




**Parameters:**


* `recs` Records. 
* `n` Records in `recs`. 
* `index` Each block's first input sample, as given to dp\_tlm\_set\_now(). Every block needs its row, or its events convert from the one before. They rise: where an index goes back, two blocks can hold one sample. 
* `ns` When that sample was taken, or [**DP\_TLM\_NO\_STAMP**](dp__tlm__core_8h.md#define-dp_tlm_no_stamp). 
* `n_blocks` Rows in `index` and `ns`, &gt;= 1. 
* `fs` Nominal sample rate, used only inside a block; &gt; 0. 
* `out` Receives `n` timestamps: [**DP\_TLM\_NO\_STAMP**](dp__tlm__core_8h.md#define-dp_tlm_no_stamp) for an event that has no place, lies before the first row, or is in a block without a time. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) on a NULL, no rows, rows that do not rise, or a bad `fs`.



```C++
dp_tlm_rec_t recs[2] = { { 10, 0.0f, 0, 0 }, { 1010, 0.0f, 0, 0 } };
uint64_t index[2] = { 0, 1000 };
int64_t ns[2] = { 5000, 1005007 }, out[2];
dp_tlm_stamps (recs, 2, index, ns, 2, 1e6, out);
// out == { 15000, 1015007 }
```
 


        

<hr>



### function dp\_tlm\_stats 

_Snapshots the context's counters. Zeroed for a NULL context._ 
```C++
dp_tlm_stats_t dp_tlm_stats (
    const dp_tlm_t * t
) 
```





**Parameters:**


* `t` Context, or NULL for an all-zero record. 



**Returns:**

The four counters as one [**dp\_tlm\_stats\_t**](structdp__tlm__stats__t.md) value.



```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> pid = tlm.probe("agc.gain_db")
>>> tlm.emit(pid, -3.5)
>>> tlm.stats()
doppler.telemetry.TelemetryStats(dropped=0, emitted=1, capacity=4096, probes=1)
>>> tlm.stats().emitted
1
```
 


        

<hr>



### function dp\_tlm\_unplaced 

_Events without a place that_ [_**dp\_tlm\_read\_placed()**_](dp__tlm__core_8h.md#function-dp_tlm_read_placed) _has left out._
```C++
uint64_t dp_tlm_unplaced (
    const dp_tlm_t * t
) 
```





**Parameters:**


* `t` Context; NULL returns 0. 



**Returns:**

Records left out over the context's lifetime. 





        

<hr>
## Public Static Functions Documentation




### function dp\_tlm\_has\_room\_for 

_Whether every probe and enable registered on_ `want` _would also register on_`t:` _the names_`t` _lacks fit in its free slots._
```C++
static inline int dp_tlm_has_room_for (
    const dp_tlm_t * t,
    const dp_tlm_t * want
) 
```



The capacity half of a composite's dry run. A composite attaches its children to a scratch context first, so a prefix too long for some child's name is refused before anything registers on the caller's; the scratch starts empty, though, so it cannot see a caller's table that is nearly full. Asked of the scratch before the real attach, this refuses that case too, and a refused attach then leaves no names behind (#1897). Names `t` already holds take no slot ([**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) is idempotent by name), so a re-attach under the same prefix always fits.



```C++
dp_tlm_t *have = dp_tlm_create (1);
dp_tlm_t *want = dp_tlm_create (1);
dp_tlm_probe (have, "a", 1);
dp_tlm_probe (want, "a", 1);
dp_tlm_probe (want, "b", 1);
int ok = dp_tlm_has_room_for (have, want);   // 1: one new name, room
dp_tlm_destroy (want);
dp_tlm_destroy (have);
return !ok;
```
 


        

<hr>



### function dp\_tlm\_set\_now 

_Gives the input index of the next block's first sample, and — when a capture is open — closes out the block just finished._ 
```C++
static inline void dp_tlm_set_now (
    dp_tlm_t * t,
    uint64_t n
) 
```



It latches the block enable, so probes registered with [**dp\_tlm\_probe()**](dp__tlm__core_8h.md#function-dp_tlm_probe) report at it, and it is what an object's [**dp\_tlm\_count()**](structdp__tlm__count.md) numbers the block's samples from.


Call once per block from whoever owns the pipeline's sample clock (`dp_tlm_set_now (tlm, clk->n)`). NULL-safe so pipeline glue can call it unconditionally.


Callers already place this at the top of the block loop, _before_ stepping, which makes it exactly the boundary a lossless capture needs: delegating here drains the PREVIOUS block, leaving the ring empty as the next one starts. That is the invariant [**dp\_tlm\_block\_bound()**](dp__tlm__core_8h.md#function-dp_tlm_block_bound) is sized against, so an existing `set_now / steps / read` loop becomes lossless by opening a capture and changing nothing else.


With no capture open it is two stores. The delegation is a cold branch on a per-block call, never a per-sample one, so it is nowhere near the hot loops [**dp\_tlm\_emit()**](dp__tlm__core_8h.md#function-dp_tlm_emit) cares about.




**Parameters:**


* `t` Context; NULL is a no-op. 
* `n` Input index of the block's first sample.


```C++
>>> from doppler.telemetry import Telemetry
>>> tlm = Telemetry(1 << 12)
>>> pid = tlm.probe("agc.gain_db")
>>> tlm.set_now(1000)           # top of the block, before stepping
>>> tlm.emit(pid, -3.5)
>>> rec = tlm.read()[0]
>>> int(rec["n"]), float(rec["value"])
(1000, -3.5)
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_TLM 

_Probe-site wrapper around_ [_**dp\_tlm\_emit()**_](dp__tlm__core_8h.md#function-dp_tlm_emit) _._
```C++
#define DP_TLM (
    ctx,
    id,
    v
) `dp_tlm_emit ((ctx), (id), (v))`
```



Instrumented hot loops use these three forms, so that a consumer building with `-DDP_TLM_DISABLE` compiles every probe site out entirely: none of the arguments is evaluated and nothing of this library is called. 


        

<hr>



### define DP\_TLM\_COUNT\_SPANS 

```C++
#define DP_TLM_COUNT_SPANS `64`
```



Stretches a [**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) keeps, so the jumps behind it are one less. 


        

<hr>



### define DP\_TLM\_LATCH 

_Probe-site wrapper around_ [_**dp\_tlm\_latch()**_](dp__tlm__core_8h.md#function-dp_tlm_latch) _; see_[_**DP\_TLM()**_](dp__tlm__core_8h.md#define-dp_tlm) _._
```C++
#define DP_TLM_LATCH (
    ctx,
    enable,
    ...
) `dp_tlm_latch ((ctx), (enable), (__VA_ARGS__))`
```



Takes the place as a compound literal, commas and all. 


        

<hr>



### define DP\_TLM\_MAX\_CARRIES 

```C++
#define DP_TLM_MAX_CARRIES `4`
```



Maximum carries on one enable; see [**dp\_tlm\_enable\_carry()**](dp__tlm__core_8h.md#function-dp_tlm_enable_carry). 


        

<hr>



### define DP\_TLM\_MAX\_ENABLES 

```C++
#define DP_TLM_MAX_ENABLES `128`
```



Maximum enables per context, the block's included. 


        

<hr>



### define DP\_TLM\_MAX\_PROBES 

```C++
#define DP_TLM_MAX_PROBES `512`
```



Maximum probes per context. Registration fails once full.


Sized for a composed object and all its children on one context (an AsyncDsssReceiver registers about thirty probes). The table is a flat array in the context, 64 bytes a probe, and nothing on the emit path scales with it; the lossless capture's ring is sized from the probes actually registered ([**dp\_tlm\_block\_bound()**](dp__tlm__core_8h.md#function-dp_tlm_block_bound)), not from this. 


        

<hr>



### define DP\_TLM\_NAME\_MAX 

```C++
#define DP_TLM_NAME_MAX `32`
```



Maximum probe-name length including the NUL terminator. 


        

<hr>



### define DP\_TLM\_NO\_STAMP 

```C++
#define DP_TLM_NO_STAMP `INT64_MIN`
```



No timestamp: what [**dp\_tlm\_stamps()**](dp__tlm__core_8h.md#function-dp_tlm_stamps) takes and gives; numpy's NaT. 


        

<hr>



### define DP\_TLM\_REC\_DTYPE\_JSON 

[_**dp\_tlm\_rec\_t**_](structdp__tlm__rec__t.md) _as a numpy-style dtype, in JSON, for a sidecar._
```C++
#define DP_TLM_REC_DTYPE_JSON `/* multi line expression */`
```



A record file is just these 16 bytes repeated, so the dtype is what makes it self-describing — `np.fromfile` needs nothing else and no doppler code at all. It is a macro rather than a string in each writer because there are two of them (dp\_tlm\_capture's `<path>-meta`, and the `doppler:telemetry` global dp\_event\_log puts in a SigMF sidecar), and two spellings of one struct's layout is a drift waiting for the day a field moves. 


        

<hr>



### define DP\_TLM\_TAKE 

_Probe-site wrapper around_ [_**dp\_tlm\_count\_take()**_](dp__tlm__core_8h.md#function-dp_tlm_count_take) _; see_[_**DP\_TLM()**_](dp__tlm__core_8h.md#define-dp_tlm) _._
```C++
#define DP_TLM_TAKE (
    count,
    n
) `dp_tlm_count_take ((count), (n))`
```



Compiled out it is the constant 0. 


        

<hr>



### define DP\_TLM\_UNPLACED 

_The_ `n` _of an event that could not be placed on the input._
```C++
#define DP_TLM_UNPLACED `UINT64_MAX`
```



All ones, so it is the largest number there is: a reader that sorts or searches on `n` has to take these records out first: [**dp\_tlm\_placed()**](dp__tlm__core_8h.md#function-dp_tlm_placed). 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

