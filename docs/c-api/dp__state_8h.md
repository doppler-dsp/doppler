

# File dp\_state.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_state.h**](dp__state_8h.md)

[Go to the source code of this file](dp__state_8h_source.md)

_The standard state_ **bytes interface** _for doppler._[More...](#detailed-description)

* `#include "doppler/clib_common.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_reader\_t**](structdp__reader__t.md) <br>_Bounds-checked read cursor over a state blob; the mirror of_ [_**dp\_writer\_t**_](structdp__writer__t.md) _with the same sticky-error model (an overrun sets_`err` _, and later reads leave their destination untouched)._ |
| struct | [**dp\_state\_hdr\_t**](structdp__state__hdr__t.md) <br>_Common 16-byte envelope at the head of every state blob._  |
| struct | [**dp\_writer\_t**](structdp__writer__t.md) <br>_Bounds-checked write cursor over a caller-owned state blob._  |
























## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_r\_bytes**](#function-dp_r_bytes) ([**dp\_reader\_t**](structdp__reader__t.md) \* r, void \* dst, size\_t n) <br> |
|  void | [**dp\_r\_cf32**](#function-dp_r_cf32) ([**dp\_reader\_t**](structdp__reader__t.md) \* r, float \_Complex \* p, size\_t n) <br> |
|  void | [**dp\_r\_f32**](#function-dp_r_f32) ([**dp\_reader\_t**](structdp__reader__t.md) \* r, float \* p, size\_t n) <br> |
|  double | [**dp\_r\_f64**](#function-dp_r_f64) ([**dp\_reader\_t**](structdp__reader__t.md) \* r) <br> |
|  const void \* | [**dp\_r\_reserve**](#function-dp_r_reserve) ([**dp\_reader\_t**](structdp__reader__t.md) \* r, size\_t n) <br> |
|  uint32\_t | [**dp\_r\_u32**](#function-dp_r_u32) ([**dp\_reader\_t**](structdp__reader__t.md) \* r) <br> |
|  uint64\_t | [**dp\_r\_u64**](#function-dp_r_u64) ([**dp\_reader\_t**](structdp__reader__t.md) \* r) <br> |
|  [**dp\_reader\_t**](structdp__reader__t.md) | [**dp\_reader\_init**](#function-dp_reader_init) (const void \* blob, size\_t cap) <br> |
|  int | [**dp\_ring\_head\_ok**](#function-dp_ring_head_ok) (size\_t head, size\_t cap) <br>_A dual-write delay ring's head, as a blob may carry it: in range._  |
|  int | [**dp\_state\_validate**](#function-dp_state_validate) (const void \* blob, size\_t expect\_bytes, uint32\_t magic, uint16\_t version) <br>_Validate a blob's envelope before trusting its payload._  |
|  void | [**dp\_w\_bytes**](#function-dp_w_bytes) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, const void \* src, size\_t n) <br> |
|  void | [**dp\_w\_cf32**](#function-dp_w_cf32) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, const float \_Complex \* p, size\_t n) <br> |
|  void | [**dp\_w\_f32**](#function-dp_w_f32) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, const float \* p, size\_t n) <br> |
|  void | [**dp\_w\_f64**](#function-dp_w_f64) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, double v) <br> |
|  void | [**dp\_w\_hdr**](#function-dp_w_hdr) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, uint32\_t magic, uint16\_t version, size\_t total) <br> |
|  void \* | [**dp\_w\_reserve**](#function-dp_w_reserve) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, size\_t n) <br> |
|  void | [**dp\_w\_u32**](#function-dp_w_u32) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, uint32\_t v) <br> |
|  void | [**dp\_w\_u64**](#function-dp_w_u64) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, uint64\_t v) <br> |
|  void | [**dp\_w\_zeros**](#function-dp_w_zeros) ([**dp\_writer\_t**](structdp__writer__t.md) \* w, size\_t n) <br> |
|  [**dp\_writer\_t**](structdp__writer__t.md) | [**dp\_writer\_init**](#function-dp_writer_init) (void \* blob, size\_t cap) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_DEFINE\_POD\_STATE**](dp__state_8h.md#define-dp_define_pod_state) (pfx, STATE\_T, MAGIC, VERSION) `[**DP\_DEFINE\_POD\_STATE\_CHECKED**](dp__state_8h.md#define-dp_define_pod_state_checked) (pfx, STATE\_T, MAGIC, VERSION, [**DP\_POD\_ANY\_OK**](dp__state_8h.md#define-dp_pod_any_ok))`<br>_DP\_DEFINE\_POD\_STATE\_CHECKED with no predicate._  |
| define  | [**DP\_DEFINE\_POD\_STATE\_CHECKED**](dp__state_8h.md#define-dp_define_pod_state_checked) (pfx, STATE\_T, MAGIC, VERSION, OK) `/* multi line expression */`<br>_Define the whole-struct state triplet for a pointer-free POD object, refusing a snapshot its object could never hold._  |
| define  | [**DP\_DEFINE\_POD\_STATE\_TLM**](dp__state_8h.md#define-dp_define_pod_state_tlm) (pfx, STATE\_T, MAGIC, VERSION, MEMBER) `/* multi line expression */`<br>_DP\_DEFINE\_POD\_STATE\_TLM\_CHECKED with no predicate._  |
| define  | [**DP\_DEFINE\_POD\_STATE\_TLM\_CHECKED**](dp__state_8h.md#define-dp_define_pod_state_tlm_checked) (pfx, STATE\_T, MAGIC, VERSION, MEMBER, OK) `/* multi line expression */`<br>_DP\_DEFINE\_POD\_STATE\_TLM\_RESTART for an object whose telemetry numbers nothing._  |
| define  | [**DP\_DEFINE\_POD\_STATE\_TLM\_RESTART**](dp__state_8h.md#define-dp_define_pod_state_tlm_restart) (pfx, STATE\_T, MAGIC, VERSION, MEMBER, OK, RESTART) `/* multi line expression */`<br>_Whole-struct POD triplet for an object carrying a live telemetry attachment (or any other non-state member that must not travel in the blob), refusing a snapshot its object could never hold._  |
| define  | [**DP\_DEFINE\_RUN**](dp__state_8h.md#define-dp_define_run) (pfx, STATE\_T, IN\_T, OUT\_T) `/* multi line expression */`<br>_Define the standard_ `<pfx>_run` _pure-transducer wrapper._ |
| define  | [**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) (a, b, c, d) `/* multi line expression */`<br> |
| define  | [**DP\_GET\_OPEN**](dp__state_8h.md#define-dp_get_open) (MAGIC, VERSION, BYTES) `/* multi line expression */`<br> |
| define  | [**DP\_POD\_ANY\_OK**](dp__state_8h.md#define-dp_pod_any_ok) (p) `((void)(p), 1)`<br> |
| define  | [**DP\_POD\_NO\_RESTART**](dp__state_8h.md#define-dp_pod_no_restart) (s) `((void)(s))`<br>_DP\_DEFINE\_POD\_STATE\_TLM\_RESTART's no-op._  |
| define  | [**DP\_R\_CHILD**](dp__state_8h.md#define-dp_r_child) (r, pfx, child\_ptr) `/* multi line expression */`<br> |
| define  | [**DP\_SET\_OPEN**](dp__state_8h.md#define-dp_set_open) (MAGIC, VERSION, BYTES) `/* multi line expression */`<br> |
| define  | [**DP\_STATE\_ENDIAN**](dp__state_8h.md#define-dp_state_endian)  `1u /\* little-endian (x86-64, arm64 — doppler targets) \*/`<br> |
| define  | [**DP\_W\_CHILD**](dp__state_8h.md#define-dp_w_child) (w, pfx, child\_ptr) `/* multi line expression */`<br> |

## Detailed Description


Serialization is module-specific (only `lo` knows it holds a phase, only `fir` knows it holds a delay line); the _bytes interface_ around it is not. This header owns that universal layer, once, for every serializable object:



* a self-describing envelope (`dp_state_hdr_t`: magic / version / endian / size) that prefixes every state blob,
* writer / reader cursors that turn hand-packing into a few bounds-checked calls,
* `dp_state_validate()` — the one check every `set_state` opens with, so a wrong-object / wrong-config / foreign-endian blob is rejected, never silently reinterpreted, and
* `DP_DEFINE_RUN()` — the identical `obj_run` pure-transducer wrapper.




The per-object ABI (the contract jm's `serializable` binding and the Rust FFI call) stays:


size\_t obj\_state\_bytes(const obj\_state\_t \*); void obj\_get\_state (const obj\_state\_t \*, void \*blob); int obj\_set\_state (obj\_state\_t \*, const void \*blob); // DP\_OK / -err


Blob layout, every object: `[  dp_state_hdr_t ] [ module payload ]` Compositions embed children as self-contained sub-blobs (each carries its own header): `[ hdr ] [ extra? ] [ child blob ]`... with state\_bytes = sizeof(hdr) + sizeof(extra) + Σ child\_state\_bytes.


Blobs are native-endian POD for same-machine / same-arch resume (thread, process, pod). The endian byte is stamped and rejected on mismatch; there is deliberately no cross-endian byte-swap. 


    
## Public Static Functions Documentation




### function dp\_r\_bytes 

```C++
static inline void dp_r_bytes (
    dp_reader_t * r,
    void * dst,
    size_t n
) 
```



Copy `n` bytes into `dst`; on overrun copy nothing and set err. 


        

<hr>



### function dp\_r\_cf32 

```C++
static inline void dp_r_cf32 (
    dp_reader_t * r,
    float _Complex * p,
    size_t n
) 
```



Read `n` complex float samples into `p`. 


        

<hr>



### function dp\_r\_f32 

```C++
static inline void dp_r_f32 (
    dp_reader_t * r,
    float * p,
    size_t n
) 
```



Read `n` float samples into `p`. 


        

<hr>



### function dp\_r\_f64 

```C++
static inline double dp_r_f64 (
    dp_reader_t * r
) 
```



Read a native double (0.0 on overrun). 


        

<hr>



### function dp\_r\_reserve 

```C++
static inline const void * dp_r_reserve (
    dp_reader_t * r,
    size_t n
) 
```



Borrow `n` bytes in place (for a child's set\_state to read); NULL on overrun. 


        

<hr>



### function dp\_r\_u32 

```C++
static inline uint32_t dp_r_u32 (
    dp_reader_t * r
) 
```



Read a native-endian uint32\_t (0 on overrun). 


        

<hr>



### function dp\_r\_u64 

```C++
static inline uint64_t dp_r_u64 (
    dp_reader_t * r
) 
```



Read a native-endian uint64\_t (0 on overrun). 


        

<hr>



### function dp\_reader\_init 

```C++
static inline dp_reader_t dp_reader_init (
    const void * blob,
    size_t cap
) 
```



Start a reader at offset 0 over `blob` of `cap` bytes. 


        

<hr>



### function dp\_ring\_head\_ok 

_A dual-write delay ring's head, as a blob may carry it: in range._ 
```C++
static inline int dp_ring_head_ok (
    size_t head,
    size_t cap
) 
```



Every dual-write ring (`buf[2 * cap]`, written at `head` and `head + cap`, read as the window `&buf[head]`) keeps `head < cap`. A blob's head is the one field such a ring indexes with, and the envelope never reads it, so a set\_state checks it here before writing anything (#2142, #2111).




**Parameters:**


* `head` The head decoded from the blob. 
* `cap` The ring's capacity, which create() fixed. 



**Returns:**

Non-zero when `head` indexes the ring. 





        

<hr>



### function dp\_state\_validate 

_Validate a blob's envelope before trusting its payload._ 
```C++
static inline int dp_state_validate (
    const void * blob,
    size_t expect_bytes,
    uint32_t magic,
    uint16_t version
) 
```



Every obj\_set\_state opens with this. `expect_bytes` is the receiving object's obj\_state\_bytes() — a blob from a different object (magic), format (version), endianness, or config/size (bytes) is rejected rather than reinterpreted. Only the header is inspected: the caller must already know `blob` holds at least sizeof(dp\_state\_hdr\_t) readable bytes.




**Parameters:**


* `blob` Blob to check; its first bytes are the header. 
* `expect_bytes` The receiving object's obj\_state\_bytes(). 
* `magic` The receiving object's FourCC tag. 
* `version` The receiving object's blob format version. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID on any mismatch (or when `expect_bytes` is smaller than the header). 





        

<hr>



### function dp\_w\_bytes 

```C++
static inline void dp_w_bytes (
    dp_writer_t * w,
    const void * src,
    size_t n
) 
```



Copy `n` bytes from `src`; on overrun write nothing and set err. 


        

<hr>



### function dp\_w\_cf32 

```C++
static inline void dp_w_cf32 (
    dp_writer_t * w,
    const float _Complex * p,
    size_t n
) 
```



Write `n` complex float samples. 


        

<hr>



### function dp\_w\_f32 

```C++
static inline void dp_w_f32 (
    dp_writer_t * w,
    const float * p,
    size_t n
) 
```



Write `n` float samples. 


        

<hr>



### function dp\_w\_f64 

```C++
static inline void dp_w_f64 (
    dp_writer_t * w,
    double v
) 
```



Write a native double. 


        

<hr>



### function dp\_w\_hdr 

```C++
static inline void dp_w_hdr (
    dp_writer_t * w,
    uint32_t magic,
    uint16_t version,
    size_t total
) 
```



Stamp the standard envelope. `total` must equal obj\_state\_bytes(). 


        

<hr>



### function dp\_w\_reserve 

```C++
static inline void * dp_w_reserve (
    dp_writer_t * w,
    size_t n
) 
```



Reserve `n` bytes and return the region (for a child's get\_state to fill); NULL on overrun. 


        

<hr>



### function dp\_w\_u32 

```C++
static inline void dp_w_u32 (
    dp_writer_t * w,
    uint32_t v
) 
```



Write a native-endian uint32\_t. 


        

<hr>



### function dp\_w\_u64 

```C++
static inline void dp_w_u64 (
    dp_writer_t * w,
    uint64_t v
) 
```



Write a native-endian uint64\_t. 


        

<hr>



### function dp\_w\_zeros 

```C++
static inline void dp_w_zeros (
    dp_writer_t * w,
    size_t n
) 
```



Write `n` zero bytes: the part of a fixed-size region no live value fills. A byte get\_state leaves alone is a byte of the caller's heap shipped in the blob (doppler#1471), and one copied from a buffer's unused tail is whatever that buffer held before  either way the blob stops being a function of the object (#2076). Like dp\_w\_reserve, an overrun writes nothing and sets the writer's sticky error. 


        

<hr>



### function dp\_writer\_init 

```C++
static inline dp_writer_t dp_writer_init (
    void * blob,
    size_t cap
) 
```



Start a writer at offset 0 over `blob` of `cap` bytes. 


        

<hr>
## Macro Definition Documentation





### define DP\_DEFINE\_POD\_STATE 

_DP\_DEFINE\_POD\_STATE\_CHECKED with no predicate._ 
```C++
#define DP_DEFINE_POD_STATE (
    pfx,
    STATE_T,
    MAGIC,
    VERSION
) `DP_DEFINE_POD_STATE_CHECKED (pfx, STATE_T, MAGIC, VERSION, DP_POD_ANY_OK )`
```



Correct only for an object none of whose values a blob can make dangerous or unreachable; an object whose blob can carry such a value needs the checked form with a real predicate. 


        

<hr>



### define DP\_DEFINE\_POD\_STATE\_CHECKED 

_Define the whole-struct state triplet for a pointer-free POD object, refusing a snapshot its object could never hold._ 
```C++
#define DP_DEFINE_POD_STATE_CHECKED (
    pfx,
    STATE_T,
    MAGIC,
    VERSION,
    OK
) `/* multi line expression */`
```



Generates `<pfx>_state_bytes/get_state/set_state` that snapshot the entire `STATE_T` after the envelope. Correct only when the struct holds no pointers (the snapshot would capture a stale address): the running state _and_ the derived config are serialized, and config restores identically into an identically-built instance. For a struct with pointers or a composition, hand-write the triplet (pack running fields / delegate to children) instead.


The envelope checks the blob's size, magic, version and endianness, never a payload field, so a blob with one field forged keeps its size and passes it (#2142: boxcar's `pos` then wrote past its ring). set\_state therefore decodes the payload into a zeroed temporary, calls the predicate `int OK (const STATE_T *)` on it  true for every state create() and the object's own methods can reach, and the same rule create() applies, stated over a stored struct (for example [**dp\_loop\_filter\_state\_ok()**](loop__filter__core_8h.md#function-dp_loop_filter_state_ok), #2641)  and commits over `s` only when it holds. Otherwise set\_state returns `DP_ERR_INVALID` and `s` is byte-identical to before.


A composition that embeds a checked child by value ANDs the child's predicate into its own, or a forged child field gets in through it. 


        

<hr>



### define DP\_DEFINE\_POD\_STATE\_TLM 

_DP\_DEFINE\_POD\_STATE\_TLM\_CHECKED with no predicate._ 
```C++
#define DP_DEFINE_POD_STATE_TLM (
    pfx,
    STATE_T,
    MAGIC,
    VERSION,
    MEMBER
) `DP_DEFINE_POD_STATE_TLM_CHECKED (pfx, STATE_T, MAGIC, VERSION, MEMBER,      \ DP_POD_ANY_OK )`
```




<hr>



### define DP\_DEFINE\_POD\_STATE\_TLM\_CHECKED 

_DP\_DEFINE\_POD\_STATE\_TLM\_RESTART for an object whose telemetry numbers nothing._ 
```C++
#define DP_DEFINE_POD_STATE_TLM_CHECKED (
    pfx,
    STATE_T,
    MAGIC,
    VERSION,
    MEMBER,
    OK
) `DP_DEFINE_POD_STATE_TLM_RESTART (pfx, STATE_T, MAGIC, VERSION, MEMBER, OK,  \ DP_POD_NO_RESTART )`
```




<hr>



### define DP\_DEFINE\_POD\_STATE\_TLM\_RESTART 

_Whole-struct POD triplet for an object carrying a live telemetry attachment (or any other non-state member that must not travel in the blob), refusing a snapshot its object could never hold._ 
```C++
#define DP_DEFINE_POD_STATE_TLM_RESTART (
    pfx,
    STATE_T,
    MAGIC,
    VERSION,
    MEMBER,
    OK,
    RESTART
) `/* multi line expression */`
```



Identical to DP\_DEFINE\_POD\_STATE\_CHECKED except that `MEMBER`  a struct member holding live pointers/ids (e.g. an object's `tlm` attachment)  is zeroed in the serialized copy (deterministic blobs, no leaked address) and kept live across set\_state (a restore must not clobber the receiving instance's attachment with the sender's stale one).


`RESTART` (s) runs once the snapshot is in place, and not when it is refused: an attachment that numbers its events ([**dp\_tlm\_event\_restart()**](dp__tlm__core_8h.md#function-dp_tlm_event_restart)) starts them over there, as the object's reset does. 


        

<hr>



### define DP\_DEFINE\_RUN 

_Define the standard_ `<pfx>_run` _pure-transducer wrapper._
```C++
#define DP_DEFINE_RUN (
    pfx,
    STATE_T,
    IN_T,
    OUT_T
) `/* multi line expression */`
```



Generates `size_t <pfx>_run(state, state_in, state_out, in, n_in, out,
max_out)`: restore `state_in` (or keep current), call `<pfx>_execute`, then export `state_out` — the `(state_in, input) -> (state_out, output)` face for elastic fan-out. For objects whose middle step is a single `_execute`; an object with a different step shape (e.g. acq's frame/push) defines its own. 


        

<hr>



### define DP\_FOURCC 

```C++
#define DP_FOURCC (
    a,
    b,
    c,
    d
) `/* multi line expression */`
```



FourCC type tag, e.g. DP\_FOURCC('A','C','Q','R'). Stored little-end-first so the bytes read as "ACQR" in a hex dump on a little-endian host. 


        

<hr>



### define DP\_GET\_OPEN 

```C++
#define DP_GET_OPEN (
    MAGIC,
    VERSION,
    BYTES
) `/* multi line expression */`
```



Open a hand-written get\_state: declare writer `_w` and stamp the header. 


        

<hr>



### define DP\_POD\_ANY\_OK 

```C++
#define DP_POD_ANY_OK (
    p
) `((void)(p), 1)`
```



A POD predicate that accepts every snapshot: the unchecked form's. 


        

<hr>



### define DP\_POD\_NO\_RESTART 

_DP\_DEFINE\_POD\_STATE\_TLM\_RESTART's no-op._ 
```C++
#define DP_POD_NO_RESTART (
    s
) `((void)(s))`
```




<hr>



### define DP\_R\_CHILD 

```C++
#define DP_R_CHILD (
    r,
    pfx,
    child_ptr
) `/* multi line expression */`
```



Restore a child from the next nested sub-blob at reader `r`.


Nest a child's self-contained sub-blob. A composition's state\_bytes sums `<child>_state_bytes(child_ptr)`; its get/set then writes/reads each child as a nested envelope. `child_ptr` may be a pointer member or the address of an embedded-by-value member (`&s->lf`). DP\_R\_CHILD returns DP\_ERR\_INVALID from the enclosing set\_state if the child rejects, so the whole restore is atomic-by-validation. 


        

<hr>



### define DP\_SET\_OPEN 

```C++
#define DP_SET_OPEN (
    MAGIC,
    VERSION,
    BYTES
) `/* multi line expression */`
```



Open a hand-written set\_state: validate, then declare reader `_r` past the header (returns the validation error from the enclosing function).


For a hand-written triplet that packs a subset of fields: the running state and every mutator's value, while create() restores the config no mutator reaches (docs/design/state-serialization.md, "What goes in the blob", #2022). Use inside `<obj>_get_state(s, blob)` / `<obj>_set_state(s, blob)` (those exact param names): open, then pack/unpack the running fields via `&_w` / `&_r`, and `return DP_OK;` from set.


void foo\_get\_state (const foo\_state\_t \*s, void \*blob) { DP\_GET\_OPEN (FOO\_MAGIC, FOO\_VERSION, foo\_state\_bytes (s)); dp\_w\_f64 (&\_w, s-&gt;gain); } int foo\_set\_state (foo\_state\_t \*s, const void \*blob) { DP\_SET\_OPEN (FOO\_MAGIC, FOO\_VERSION, foo\_state\_bytes (s)); s-&gt;gain = dp\_r\_f64 (&\_r); return DP\_OK; } 


        

<hr>



### define DP\_STATE\_ENDIAN 

```C++
#define DP_STATE_ENDIAN `1u /* little-endian (x86-64, arm64 — doppler targets) */`
```



Host byte-order tag stamped in every blob: 1 = little, 2 = big. 


        

<hr>



### define DP\_W\_CHILD 

```C++
#define DP_W_CHILD (
    w,
    pfx,
    child_ptr
) `/* multi line expression */`
```



Write a child's state as a nested sub-blob at writer `w`. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_state.h`

