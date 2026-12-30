

# File wfm\_data.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_data.h**](wfm__data_8h.md)

[Go to the source code of this file](wfm__data_8h_source.md)

_A frame's data source: where a_ `data:LEN` _payload's bits come from._[More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/dp_state.h"`
* `#include "doppler/wfm/wfm_frame.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_wfm\_data\_stats\_t**](structdp__wfm__data__stats__t.md) <br>_What a source has done so far: the truth a record carries._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_wfm\_data\_pacing\_t**](#enum-dp_wfm_data_pacing_t)  <br>_Whether frames are due at a time (_ `--realtime` _) or on demand._ |
| typedef struct dp\_wfm\_data\_src | [**dp\_wfm\_data\_src\_t**](#typedef-dp_wfm_data_src_t)  <br>_Opaque; see_ [_**dp\_wfm\_data\_create**_](wfm__data_8h.md#function-dp_wfm_data_create) _._ |
| enum  | [**dp\_wfm\_data\_status\_t**](#enum-dp_wfm_data_status_t)  <br>_What a request for the next frame's data produced._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* | [**dp\_wfm\_data\_create**](#function-dp_wfm_data_create) (const char \* data, const char \* path, size\_t len, const char \* fill, const char \*\* why) <br>_Build a data source from a Field or from a path. NULL on refusal._  |
|  [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* | [**dp\_wfm\_data\_create\_fd**](#function-dp_wfm_data_create_fd) (int fd, size\_t len, const char \* fill, const char \*\* why) <br>_Build a data source over an open file descriptor. NULL on refusal._  |
|  [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* | [**dp\_wfm\_data\_create\_seq**](#function-dp_wfm_data_create_seq) (const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* data, const char \* path, size\_t len, const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* fill, const char \*\* why) <br>_Build a data source from a source's own members. NULL on refusal._  |
|  void | [**dp\_wfm\_data\_destroy**](#function-dp_wfm_data_destroy) ([**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s) <br>_Free a source; closes a file it opened itself. NULL is a no-op._  |
|  int | [**dp\_wfm\_data\_file\_identity**](#function-dp_wfm_data_file_identity) (const char \* path, uint64\_t \* bits, uint64\_t \* h) <br>_A regular file's identity, as a record carries it: its length in bits and the_ `dp_hash64()` _of all its octets._ |
|  [**dp\_wfm\_data\_status\_t**](wfm__data_8h.md#enum-dp_wfm_data_status_t) | [**dp\_wfm\_data\_frame**](#function-dp_wfm_data_frame) ([**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, [**dp\_wfm\_data\_pacing\_t**](wfm__data_8h.md#enum-dp_wfm_data_pacing_t) pacing, size\_t reps, uint8\_t \* out, size\_t max\_out) <br>_The next frame's data field under a pacing: THE rule for idle frames._  |
|  void | [**dp\_wfm\_data\_get\_state**](#function-dp_wfm_data_get_state) (const [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, void \* blob) <br>_Serialize the source into_ `blob` _, of_[_**dp\_wfm\_data\_state\_bytes**_](wfm__data_8h.md#function-dp_wfm_data_state_bytes) _bytes. A no-op when it refuses._ |
|  [**dp\_wfm\_data\_status\_t**](wfm__data_8h.md#enum-dp_wfm_data_status_t) | [**dp\_wfm\_data\_idle**](#function-dp_wfm_data_idle) ([**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, size\_t reps, uint8\_t \* out, size\_t max\_out) <br>_Write an idle frame's data field: all fill,_ `reps` _times._ |
|  uint64\_t | [**dp\_wfm\_data\_length\_bits**](#function-dp_wfm_data_length_bits) (const char \* data, const char \* path) <br>_A source's length in bits, known before it is built; 0 for a stream._  |
|  [**dp\_wfm\_data\_status\_t**](wfm__data_8h.md#enum-dp_wfm_data_status_t) | [**dp\_wfm\_data\_next**](#function-dp_wfm_data_next) ([**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, size\_t reps, uint8\_t \* out, size\_t max\_out, int timeout\_ms) <br>_Write the next frame's data field: ONE chunk of_ `LEN` _bits, written_`reps` _times._ |
|  int | [**dp\_wfm\_data\_set\_state**](#function-dp_wfm_data_set_state) ([**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, const void \* blob) <br>_Restore a source built with the same config from_ `blob` _._ |
|  void | [**dp\_wfm\_data\_set\_stop\_fn**](#function-dp_wfm_data_set_stop_fn) ([**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, int(\*)(void) fn) <br>_Tell a source how to learn that a stop was requested._  |
|  size\_t | [**dp\_wfm\_data\_state\_bytes**](#function-dp_wfm_data_state_bytes) (const [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s) <br>_Bytes in the source's state blob; 0 when it refuses (_ [_**dp\_wfm\_data\_state\_refusal**_](wfm__data_8h.md#function-dp_wfm_data_state_refusal) _)._ |
|  const char \* | [**dp\_wfm\_data\_state\_refusal**](#function-dp_wfm_data_state_refusal) (const [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s) <br>_Why a source's state cannot be serialized, or NULL when it can._  |
|  void | [**dp\_wfm\_data\_stats**](#function-dp_wfm_data_stats) (const [**dp\_wfm\_data\_src\_t**](wfm__data_8h.md#typedef-dp_wfm_data_src_t) \* s, [**dp\_wfm\_data\_stats\_t**](structdp__wfm__data__stats__t.md) \* out) <br>_What the source has done so far._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WFM\_DATA\_STATE\_MAGIC**](wfm__data_8h.md#define-dp_wfm_data_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('W', 'F', 'D', 'S')`<br>_The data source's state blob type tag (_ [_**dp\_state.h**_](dp__state_8h.md) _)._ |
| define  | [**DP\_WFM\_DATA\_STATE\_VERSION**](wfm__data_8h.md#define-dp_wfm_data_state_version)  `1u`<br>_The data source's state blob format version._  |

## Detailed Description


A frame declares how many bits its payload carries, `data:LEN`, and a data source supplies them, `LEN` at a time, one chunk per frame (docs/design/frames.md, "Sending"). The source is one of:



|built from   |is a   |frames    |
|-----|-----|-----|
|a literal Field (`0x…`, `0101`)   |finite   |`ceil(bits / LEN)`    |
|a generated Field with `LEN > 0`   |finite   |the same    |
|`pn:0:REG[:SEED[:POLY]]`   |stream   |never ends, never pauses    |
|a regular file   |finite   |`ceil(8 * bytes / LEN)`    |
|stdin, a pipe (any other fd)   |stream   |until the input ends   |






`--data none` is not a source: it means no data at all (continuous DSSS sends its code alone), so a face that reads `none` builds no source, and [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) refuses the word as text outside the grammar.


A file and a pipe carry **packed** octets, unpacked MSB first by `dp_bytes_to_bin`. `LEN` need not be a multiple of 8: an octet can straddle two frames, and the source keeps the leftover bits for the next.


**Every refusal that can be decided before the first sample is decided at create** (§4.4): a finite source whose length is not a multiple of `LEN` needs a fill, a pipe needs one (its length is unknowable up front) unless `LEN` is 1, and an empty finite source is refused. A one-bit frame has no remainder to pad, and an idle frame with no fill is an error that ends the run, so a one-bit pipe  continuous DSSS reads one bit per data symbol  is complete without one, as long as nothing paces it. The last frame of a finite source is padded with the fill, tiled from its first bit.


**Each chunk has one of three outcomes** (§4.5): a frame of data, nothing yet, or the end. _Nothing yet_ happens only when a caller asks with a timeout and a pipe has not delivered; the bits already read are kept for the next frame, and it is the paced caller that decides to send an idle frame instead, all fill (§4.1). An unpaced caller asks with no timeout and waits, as `cat` does.


A source read from an fd hashes every octet it reads with `dp_hash64()`, so a record can identify the file without reading it twice (§4.8).


**A source resumes bit for bit when its bytes can be had again** ([**dp\_wfm\_data\_get\_state**](wfm__data_8h.md#function-dp_wfm_data_get_state)): a Field, `pn:0` and a regular file. A pipe cannot  the octets it has delivered are gone  so its state is refused at both ends, and [**dp\_wfm\_data\_state\_refusal**](wfm__data_8h.md#function-dp_wfm_data_state_refusal) says why. 


    
## Public Types Documentation




### enum dp\_wfm\_data\_pacing\_t 

_Whether frames are due at a time (_ `--realtime` _) or on demand._
```C++
enum dp_wfm_data_pacing_t {
    DP_WFM_DATA_UNPACED = 0,
    DP_WFM_DATA_PACED = 1
};
```




<hr>



### typedef dp\_wfm\_data\_src\_t 

_Opaque; see_ [_**dp\_wfm\_data\_create**_](wfm__data_8h.md#function-dp_wfm_data_create) _._
```C++
typedef struct dp_wfm_data_src dp_wfm_data_src_t;
```




<hr>



### enum dp\_wfm\_data\_status\_t 

_What a request for the next frame's data produced._ 
```C++
enum dp_wfm_data_status_t {
    DP_WFM_DATA_FRAME = 0,
    DP_WFM_DATA_NOT_YET = 1,
    DP_WFM_DATA_END = 2,
    DP_WFM_DATA_ERROR = 3,
    DP_WFM_DATA_IDLE = 4
};
```




<hr>
## Public Functions Documentation




### function dp\_wfm\_data\_create 

_Build a data source from a Field or from a path. NULL on refusal._ 
```C++
dp_wfm_data_src_t * dp_wfm_data_create (
    const char * data,
    const char * path,
    size_t len,
    const char * fill,
    const char ** why
) 
```



Exactly one of `data` and `path` is given: `--data` and `--data-from-file` are one exclusive pair (§4.9), and both is refused.




**Parameters:**


* `data` a Field (`0x…`, `0101`, `pn:N:…`, or `pn:0:REG[:SEED[:POLY]]` for an endless seeded stream); NULL when `path` is given. `data:LEN` and `*REPS` on a stream are refused. 
* `path` a file, or `-` for stdin; NULL when `data` is given. 
* `len` bits per frame, `LEN` of the frame's `data:LEN`; &gt; 0. 
* `fill` a Field whose bits pad the last frame and fill an idle one, or NULL for none. `data:LEN` is refused as a fill. 
* `why` optional; receives a STATIC sentence naming the cause of a refusal (a Field's is the parser's own). Not untouched on success: parsing a Field first sets it to NULL, so read it only after a NULL return. A remainder is stated in bits by the caller, from [**dp\_wfm\_data\_length\_bits**](wfm__data_8h.md#function-dp_wfm_data_length_bits). 



**Returns:**

the source, or NULL: text outside the grammar, a file that cannot be opened, an empty finite source, a finite source that does not divide into `LEN`-bit frames with no fill, or a pipe with no fill and a `LEN` above 1.



```C++
const char     *why;
dp_wfm_data_src_t *s = dp_wfm_data_create ("0xABCD", NULL, 8, NULL, &why);
uint8_t         b[8];
dp_wfm_data_next (s, 1, b, sizeof b, -1); // DP_WFM_DATA_FRAME: 1010 1011
dp_wfm_data_next (s, 1, b, sizeof b, -1); // DP_WFM_DATA_FRAME: 1100 1101
dp_wfm_data_next (s, 1, b, sizeof b, -1); // DP_WFM_DATA_END
dp_wfm_data_destroy (s);
```
 


        

<hr>



### function dp\_wfm\_data\_create\_fd 

_Build a data source over an open file descriptor. NULL on refusal._ 
```C++
dp_wfm_data_src_t * dp_wfm_data_create_fd (
    int fd,
    size_t len,
    const char * fill,
    const char ** why
) 
```



What [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) does for a path, over an fd the caller already holds: a regular file is finite and its length comes from `fstat`; anything else (a pipe, a terminal, a socket) is a stream and needs `fill`. The source never closes `fd`.




**Parameters:**


* `fd` an open, readable file descriptor; the caller keeps ownership and closes it after [**dp\_wfm\_data\_destroy**](wfm__data_8h.md#function-dp_wfm_data_destroy). A negative `fd`, or one `fstat` fails on, is refused. 
* `len` bits per frame, `LEN` of the frame's `data:LEN`; &gt; 0. 
* `fill` a Field whose bits pad the last frame and fill an idle one, or NULL for none. A stream over `fd` needs one unless `len` is 1. 
* `why` optional; receives a STATIC sentence naming the cause of a refusal. With a `fill` it is set to NULL even on success (the Field parser clears it first), so read it only after a NULL return. 



**Returns:**

the source, owned by the caller and freed with [**dp\_wfm\_data\_destroy**](wfm__data_8h.md#function-dp_wfm_data_destroy); or NULL: `len` of 0, a fill outside the grammar, an unreadable `fd`, an empty regular file, a regular file that does not divide into `LEN`-bit frames with no fill, or a stream with no fill and a `LEN` above 1. 





        

<hr>



### function dp\_wfm\_data\_create\_seq 

_Build a data source from a source's own members. NULL on refusal._ 
```C++
dp_wfm_data_src_t * dp_wfm_data_create_seq (
    const dp_wfm_seq_t * data,
    const char * path,
    size_t len,
    const dp_wfm_seq_t * fill,
    const char ** why
) 
```



What [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) does from text, from the representation a `dp_wfm_source_t` carries: `data` is a `dp_wfm_seq_t`  a literal (a bit array from Python, a parsed Field from the CLI or a scene) or a finite generated sequence  and `fill` likewise, rendered once through `dp_wfm_seq_bits()`. Exactly one of `data` (with `len > 0`) and `path`; the refusals are [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create)'s.




**Parameters:**


* `data` the data sequence, or NULL / `len == 0` with `path`. 
* `path` a file, or `-` for stdin; NULL with `data`. 
* `len` bits per frame; &gt; 0. 
* `fill` the fill sequence, or NULL / `len == 0` for none. 
* `why` optional; receives a STATIC reason for a refusal. 



**Returns:**

the source, owned by the caller and freed with [**dp\_wfm\_data\_destroy**](wfm__data_8h.md#function-dp_wfm_data_destroy), or NULL on any refusal [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) names (both or neither of `data` and `path`, a zero `len`, a sequence that renders no bits, ...).



```C++
static const uint8_t bits[12] = { 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0 };
const dp_wfm_seq_t      data = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
                              .len = 12 };
const dp_wfm_seq_t      fill = { .kind = DP_WFM_SEQ_DOTTED, .len = 2 };
const char          *why;
dp_wfm_data_src_t *s = dp_wfm_data_create_seq (&data, NULL, 8, &fill, &why);
if (!s)
  return 1;
dp_wfm_data_stats_t st;
dp_wfm_data_stats (s, &st);
if (st.total_bits != 12) // two 8-bit frames, the second padded
  return 1;
dp_wfm_data_destroy (s);
```
 


        

<hr>



### function dp\_wfm\_data\_destroy 

_Free a source; closes a file it opened itself. NULL is a no-op._ 
```C++
void dp_wfm_data_destroy (
    dp_wfm_data_src_t * s
) 
```





**Parameters:**


* `s` the source, or NULL. A descriptor handed to [**dp\_wfm\_data\_create\_fd**](wfm__data_8h.md#function-dp_wfm_data_create_fd) stays open; stdin is never closed. 




        

<hr>



### function dp\_wfm\_data\_file\_identity 

_A regular file's identity, as a record carries it: its length in bits and the_ `dp_hash64()` _of all its octets._
```C++
int dp_wfm_data_file_identity (
    const char * path,
    uint64_t * bits,
    uint64_t * h
) 
```



What a source over the same file reports in its stats once it has read to the end (`bits` and `hash`), computed here without building one. A replay compares it with the record's and refuses a file that differs (docs/design/frames.md, "Sending"), before the first sample.




**Parameters:**


* `path` a regular file; `-` and anything that is not a regular file (a pipe, a FIFO) have no identity to read up front. 
* `bits` receives `8 * octets`; may be NULL. 
* `h` receives the hash. 



**Returns:**

0, or -1 when `path` cannot be opened, is not a regular file, or a read fails.



```C++
FILE *f = fopen ("ident.bin", "wb");
if (!f || fwrite ("foobar", 1, 6, f) != 6)
  return 1;
fclose (f);
uint64_t bits, h;
const int rc = dp_wfm_data_file_identity ("ident.bin", &bits, &h);
remove ("ident.bin");
if (rc != 0 || bits != 48 || h != UINT64_C (0x85944171f73967e8))
  return 1; // 6 octets, and FNV-1a 64 of "foobar"
if (dp_wfm_data_file_identity ("-", &bits, &h) != -1)
  return 1; // stdin has no identity to read up front
```
 


        

<hr>



### function dp\_wfm\_data\_frame 

_The next frame's data field under a pacing: THE rule for idle frames._ 
```C++
dp_wfm_data_status_t dp_wfm_data_frame (
    dp_wfm_data_src_t * s,
    dp_wfm_data_pacing_t pacing,
    size_t reps,
    uint8_t * out,
    size_t max_out
) 
```



§4.5 in one place: only a paced caller gets idle frames. Paced, the source is asked without waiting, and _nothing yet_ becomes an all-fill idle frame ([**dp\_wfm\_data\_idle**](wfm__data_8h.md#function-dp_wfm_data_idle)), so the carrier and the frame timing never break. Unpaced, it waits for as long as the data takes and never sends an idle frame. Every frame-pulling caller goes through this, so no caller has to remember which timeout means which.




**Parameters:**


* `s` the source. 
* `pacing` DP\_WFM\_DATA\_PACED asks with a timeout of 0 and turns _nothing yet_ into an idle frame; DP\_WFM\_DATA\_UNPACED waits (timeout -1), and says _nothing yet_ only when a stop ended the wait. 
* `reps` the field's repetitions; 0 means one. 
* `out` receives `LEN * reps` bits, one per byte. 
* `max_out` capacity of `out` in bits. 



**Returns:**

DP\_WFM\_DATA\_FRAME, DP\_WFM\_DATA\_IDLE (paced only), DP\_WFM\_DATA\_END or DP\_WFM\_DATA\_ERROR.



```C++
const char     *why;
dp_wfm_data_src_t *s = dp_wfm_data_create ("0xABCD", NULL, 16, "10", &why);
uint8_t         b[16];
// A Field never pauses, so this is a data frame: 1010 1011 1100 1101.
// A paced pipe with nothing yet would give DP_WFM_DATA_IDLE, b all fill.
if (dp_wfm_data_frame (s, DP_WFM_DATA_PACED, 1, b, sizeof b)
        != DP_WFM_DATA_FRAME
    || b[0] != 1 || b[1] != 0)
  return 1;
if (dp_wfm_data_frame (s, DP_WFM_DATA_PACED, 1, b, sizeof b) != DP_WFM_DATA_END)
  return 1; // 16 bits in 16-bit frames: one frame, then the end
dp_wfm_data_destroy (s);
```
 


        

<hr>



### function dp\_wfm\_data\_get\_state 

_Serialize the source into_ `blob` _, of_[_**dp\_wfm\_data\_state\_bytes**_](wfm__data_8h.md#function-dp_wfm_data_state_bytes) _bytes. A no-op when it refuses._
```C++
void dp_wfm_data_get_state (
    const dp_wfm_data_src_t * s,
    void * blob
) 
```





**Parameters:**


* `s` the source. 
* `blob` receives the blob; at least [**dp\_wfm\_data\_state\_bytes**](wfm__data_8h.md#function-dp_wfm_data_state_bytes) bytes, untouched when that is 0. 




        

<hr>



### function dp\_wfm\_data\_idle 

_Write an idle frame's data field: all fill,_ `reps` _times._
```C++
dp_wfm_data_status_t dp_wfm_data_idle (
    dp_wfm_data_src_t * s,
    size_t reps,
    uint8_t * out,
    size_t max_out
) 
```



What a paced caller sends when [**dp\_wfm\_data\_next**](wfm__data_8h.md#function-dp_wfm_data_next) says DP\_WFM\_DATA\_NOT\_YET, so the carrier and the frame timing never break. It consumes no source bits (a partial chunk already read waits for the next data frame) and is counted in `idle_frames`.




**Parameters:**


* `s` the source. 
* `reps` the field's repetitions; 0 means one. 
* `out` receives `LEN * reps` fill bits, one per byte, the fill tiled from its first bit. 
* `max_out` capacity of `out` in bits. 



**Returns:**

DP\_WFM\_DATA\_FRAME, or DP\_WFM\_DATA\_ERROR when the source has no fill or `out` is too small. 





        

<hr>



### function dp\_wfm\_data\_length\_bits 

_A source's length in bits, known before it is built; 0 for a stream._ 
```C++
uint64_t dp_wfm_data_length_bits (
    const char * data,
    const char * path
) 
```



What a caller needs before the first sample: how many `LEN`-bit frames a finite source makes, `ceil(bits / LEN)`, and  when [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) refuses a source that leaves a remainder with no fill  the numbers to state that remainder in. Exactly one of `data` and `path`, as [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) takes them.




**Parameters:**


* `data` a Field, as [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create) takes it; NULL when `path` is given. 
* `path` a file; NULL when `data` is given. `-` (stdin) is a stream and gives 0. 



**Returns:**

the bits of a literal or generated Field, or of a regular file; 0 for a stream (`pn:0:…`, `-`, a pipe), for text outside the grammar, and for a file that cannot be opened. A 0 does not say which, so call this after a successful [**dp\_wfm\_data\_create**](wfm__data_8h.md#function-dp_wfm_data_create), where the source is known to exist and its stats say whether it is a stream.



```C++
const uint64_t n = dp_wfm_data_length_bits ("0xABC", NULL);   // 12
// in 8-bit frames: the last holds n % 8 = 4 and is 8 - 4 = 4 short
```
 


        

<hr>



### function dp\_wfm\_data\_next 

_Write the next frame's data field: ONE chunk of_ `LEN` _bits, written_`reps` _times._
```C++
dp_wfm_data_status_t dp_wfm_data_next (
    dp_wfm_data_src_t * s,
    size_t reps,
    uint8_t * out,
    size_t max_out,
    int timeout_ms
) 
```



A repeated data field (`data:LEN*REPS`) is one draw sent again, never fresh draws (docs/design/frames.md), so the source advances by `LEN` bits per frame whatever `reps` is. The last chunk of a finite source, or of a pipe that closes mid-chunk, is padded with the fill.




**Parameters:**


* `s` the source. 
* `reps` the field's repetitions; 0 means one. 
* `out` receives `LEN * reps` bits, one per byte. 
* `max_out` capacity of `out` in bits. 
* `timeout_ms` how long to wait for a pipe: -1 waits for as long as it takes (unpaced), 0 does not wait at all. A stop ends the wait: [**dp\_wfm\_data\_set\_stop\_fn()**](wfm__data_8h.md#function-dp_wfm_data_set_stop_fn). 



**Returns:**

DP\_WFM\_DATA\_FRAME, or DP\_WFM\_DATA\_NOT\_YET (nothing written; the bits already read are kept), DP\_WFM\_DATA\_END (nothing written), or DP\_WFM\_DATA\_ERROR (a read failed, or `out` is smaller than `LEN * reps`). 





        

<hr>



### function dp\_wfm\_data\_set\_state 

_Restore a source built with the same config from_ `blob` _._
```C++
int dp_wfm_data_set_state (
    dp_wfm_data_src_t * s,
    const void * blob
) 
```



The receiving source must be the same kind over the same length in the same `LEN`. A file is re-read from its start up to the blob's octet offset and the `dp_hash64` of that prefix must equal the blob's: a file that changed under the checkpoint is refused, never resumed into different data. Nothing changes on a refusal.




**Parameters:**


* `s` the receiving source, built with the same config as the one the blob came from. 
* `blob` a blob from [**dp\_wfm\_data\_get\_state**](wfm__data_8h.md#function-dp_wfm_data_get_state). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID: a bad envelope, another kind, size or `LEN`, a pipe, a position past the end, or a prefix whose hash differs.



```C++
const char     *why;
dp_wfm_data_src_t *a = dp_wfm_data_create ("0xABCD", NULL, 8, NULL, &why);
dp_wfm_data_src_t *b = dp_wfm_data_create ("0xABCD", NULL, 8, NULL, &why);
uint8_t         x[8], y[8], blob[256];
if (dp_wfm_data_state_bytes (a) > sizeof blob)
  return 1;
dp_wfm_data_next (a, 1, x, sizeof x, -1); // 1010 1011
dp_wfm_data_get_state (a, blob);
if (dp_wfm_data_set_state (b, blob) != DP_OK)
  return 1;
dp_wfm_data_next (a, 1, x, sizeof x, -1); // 1100 1101
dp_wfm_data_next (b, 1, y, sizeof y, -1); // the same frame
if (memcmp (x, y, sizeof x) != 0)
  return 1;
dp_wfm_data_destroy (a);
dp_wfm_data_destroy (b);
```
 


        

<hr>



### function dp\_wfm\_data\_set\_stop\_fn 

_Tell a source how to learn that a stop was requested._ 
```C++
void dp_wfm_data_set_stop_fn (
    dp_wfm_data_src_t * s,
    int(*)(void) fn
) 
```



A wait for a pipe asks `fn` between two slices, on the caller's thread, and ends when it returns non-zero. It is the caller's to give, as for [**dp\_wfm\_reader\_set\_stop\_fn()**](wfm__reader__core_8h.md#function-dp_wfm_reader_set_stop_fn). The composer installs one that Ctrl+C and [**dp\_interrupt()**](dp__interrupt_8h.md#function-dp_interrupt) set off.




**Parameters:**


* `s` the source. 
* `fn` the question; NULL, the default, never stops a wait.


```C++
#include "doppler/dp_interrupt.h"
const char        *why;
dp_wfm_data_src_t *s = dp_wfm_data_create ("0xABCD", NULL, 8, NULL, &why);
dp_wfm_data_set_stop_fn (s, dp_interrupted);
dp_wfm_data_destroy (s);
```
 


        

<hr>



### function dp\_wfm\_data\_state\_bytes 

_Bytes in the source's state blob; 0 when it refuses (_ [_**dp\_wfm\_data\_state\_refusal**_](wfm__data_8h.md#function-dp_wfm_data_state_refusal) _)._
```C++
size_t dp_wfm_data_state_bytes (
    const dp_wfm_data_src_t * s
) 
```



The blob carries only what RUNS  the counts, the end latch, and the position: a Field's cursor, `pn:0`'s register (a nested `dp_pn` blob), or a file's residue and running hash. The bits, the fill and `LEN` are config, rebuilt by the create that built the receiving source.




**Parameters:**


* `s` the source; NULL gives 0. 



**Returns:**

the blob size in bytes, fixed by the source's config (the same for every call on one source), or 0 for a pipe or NULL. 





        

<hr>



### function dp\_wfm\_data\_state\_refusal 

_Why a source's state cannot be serialized, or NULL when it can._ 
```C++
const char * dp_wfm_data_state_refusal (
    const dp_wfm_data_src_t * s
) 
```



A pipe (stdin, a FIFO, a socket) is the one source that cannot resume: the octets it has delivered are gone, so a blob could only restart it from wherever the pipe is now  different data under the same frame count. It is refused at BOTH ends: [**dp\_wfm\_data\_state\_bytes**](wfm__data_8h.md#function-dp_wfm_data_state_bytes) is 0, so a checkpoint fails when it is taken rather than on the pod that relies on it, and [**dp\_wfm\_data\_set\_state**](wfm__data_8h.md#function-dp_wfm_data_set_state) is `DP_ERR_INVALID`.




**Parameters:**


* `s` the source; NULL gives NULL. 



**Returns:**

NULL, or a STATIC sentence naming the cause. 





        

<hr>



### function dp\_wfm\_data\_stats 

_What the source has done so far._ 
```C++
void dp_wfm_data_stats (
    const dp_wfm_data_src_t * s,
    dp_wfm_data_stats_t * out
) 
```





**Parameters:**


* `s` the source; NULL writes an all-zero `out`. 
* `out` receives a copy of the counts ([**dp\_wfm\_data\_stats\_t**](structdp__wfm__data__stats__t.md)); a NULL `out` is a no-op. 




        

<hr>
## Macro Definition Documentation





### define DP\_WFM\_DATA\_STATE\_MAGIC 

_The data source's state blob type tag (_ [_**dp\_state.h**_](dp__state_8h.md) _)._
```C++
#define DP_WFM_DATA_STATE_MAGIC `DP_FOURCC ('W', 'F', 'D', 'S')`
```




<hr>



### define DP\_WFM\_DATA\_STATE\_VERSION 

_The data source's state blob format version._ 
```C++
#define DP_WFM_DATA_STATE_VERSION `1u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_data.h`

