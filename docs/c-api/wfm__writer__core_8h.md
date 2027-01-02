

# File wfm\_writer\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm\_writer**](dir_b07d3bab2c69a70a146b9de213e56c65.md) **>** [**wfm\_writer\_core.h**](wfm__writer__core_8h.md)

[Go to the source code of this file](wfm__writer__core_8h_source.md)

_Output file types for generated IQ: raw / csv / BLUE-1000 + SigMF meta._ [More...](#detailed-description)

* `#include <stdbool.h>`
* `#include <stdio.h>`
* `#include "doppler/clib_common.h"`
* `#include "doppler/wfm/wfm_compose.h"`
* `#include "doppler/dp_interrupt_guard/dp_interrupt_guard_core.h"`

















## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_wfm\_filetype\_t**](#enum-dp_wfm_filetype_t)  <br>_Output file type._  |
| typedef struct dp\_wfm\_writer\_state | [**dp\_wfm\_writer\_state\_t**](#typedef-dp_wfm_writer_state_t)  <br>_Opaque writer handle (struct defined in wfm\_writer\_core.c)._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_wfm\_blue\_write\_hcb**](#function-dp_wfm_blue_write_hcb) (FILE \* fp, int sample\_type, int endian, double fs, double fc, double data\_start, size\_t total\_samples, int detached, double t0\_unix\_sec) <br>_Write a complete 512-byte BLUE/Platinum type-1000 Header Control Block._  |
|  char \* | [**dp\_wfm\_sigmf\_meta\_json**](#function-dp_wfm_sigmf_meta_json) (int sample\_type, int endian, double fs, double fc, double t0\_unix\_sec, const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs) <br>_Build a SigMF_ `.sigmf-meta` _JSON document for a generated capture._ |
|  char \* | [**dp\_wfm\_sigmf\_meta\_json\_ex**](#function-dp_wfm_sigmf_meta_json_ex) (int sample\_type, int endian, double fs, double fc, double t0\_unix\_sec, const [**dp\_wfm\_segment\_t**](structdp__wfm__segment__t.md) \* segs, size\_t n\_segs, const char \* extra\_global\_json, const char \*const \* annotations, size\_t n\_ann) <br>[_**dp\_wfm\_sigmf\_meta\_json()**_](wfm__writer__core_8h.md#function-dp_wfm_sigmf_meta_json) _plus the two things a caller can add to it._ |
|  int | [**dp\_wfm\_writer\_add\_keyword**](#function-dp_wfm_writer_add_keyword) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* w, const char \* tag, char type, const void \* value, size\_t count) <br>_Attach a BLUE extended-header keyword (a tag/value pair)._  |
|  int | [**dp\_wfm\_writer\_annotate**](#function-dp_wfm_writer_annotate) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state, const [**dp\_wfm\_compose\_state\_t**](wfm__compose_8h.md#typedef-dp_wfm_compose_state_t) \* scene) <br>_Annotate the capture with a scene's sources: the SigMF sidecar close() writes gets one annotation per source per instance._  |
|  double | [**dp\_wfm\_writer\_clip\_fraction**](#function-dp_wfm_writer_clip_fraction) (const [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* w) <br>_Fraction (0..1) of I/Q components the integer quantizer saturated. Always 0 unless_ [_**dp\_wfm\_writer\_track\_clipping()**_](wfm__writer__core_8h.md#function-dp_wfm_writer_track_clipping) _was enabled._ |
|  int | [**dp\_wfm\_writer\_close**](#function-dp_wfm_writer_close) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* w) <br>_Flush, patch the BLUE data\_size from the actual count (if seekable), write any attached extended-header keywords, and free the writer (does not close the FILE\*)._  |
|  [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* | [**dp\_wfm\_writer\_create**](#function-dp_wfm_writer_create) (const char \* path, double fs, int file\_type, int sample\_type, int endian, double fc, size\_t total, double headroom, double t0, bool sidecar) <br>_Open a capture for writing._  |
|  int | [**dp\_wfm\_writer\_destroy**](#function-dp_wfm_writer_destroy) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state) <br>_Finalise and free — the object binding's fallible destructor._  |
|  const char \* | [**dp\_wfm\_writer\_error**](#function-dp_wfm_writer_error) (const [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state) <br>_What a failed write has left of the capture, as a sentence._  |
|  int | [**dp\_wfm\_writer\_flush**](#function-dp_wfm_writer_flush) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state) <br>_Make written samples durable and observable, without finishing._  |
|  double | [**dp\_wfm\_writer\_get\_clip\_fraction**](#function-dp_wfm_writer_get_clip_fraction) (const [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state) <br>_Fraction (0..1) of I/Q components that saturated: the_ `clip_fraction` _property, identical to_[_**dp\_wfm\_writer\_clip\_fraction()**_](wfm__writer__core_8h.md#function-dp_wfm_writer_clip_fraction) _._ |
|  bool | [**dp\_wfm\_writer\_get\_clipped**](#function-dp_wfm_writer_get_clipped) (const [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state) <br>_Whether the integer quantizer saturated any component: the_ `clipped` _property._ |
|  double | [**dp\_wfm\_writer\_get\_peak\_dbfs**](#function-dp_wfm_writer_get_peak_dbfs) (const [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state) <br>_Largest per-axis magnitude written so far, in dBFS: the_ `peak_dbfs` _property._ |
|  [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* | [**dp\_wfm\_writer\_open**](#function-dp_wfm_writer_open) (FILE \* fp, [**dp\_wfm\_filetype\_t**](wfm__writer__core_8h.md#enum-dp_wfm_filetype_t) ft, int sample\_type, int endian, double fs, double fc, size\_t total\_samples, double t0\_unix\_sec) <br>_Open a writer on an already-open stream._  |
|  double | [**dp\_wfm\_writer\_peak**](#function-dp_wfm_writer_peak) (const [**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* w) <br>_Largest per-axis magnitude max(\|I\|,\|Q\|) written so far (pre-clip, after gain; full-scale 1.0). &gt; 1.0 ⇒ integer output clipped; peak\_dBFS = 20\*log10(peak)._  |
|  void | [**dp\_wfm\_writer\_set\_gain**](#function-dp_wfm_writer_set_gain) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* w, double gain) <br>_Set the output gain (linear; default 1.0). For headroom H dB pass 10^(−H/20). Stored as float; applies to later writes only._  |
|  void | [**dp\_wfm\_writer\_track\_clipping**](#function-dp_wfm_writer_track_clipping) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state, int on) <br>_Enable the per-component clip_ _counter_ _(off by default; peak is always on). Only writes made after enabling are counted._ |
|  size\_t | [**dp\_wfm\_writer\_write**](#function-dp_wfm_writer_write) ([**dp\_wfm\_writer\_state\_t**](wfm__writer__core_8h.md#typedef-dp_wfm_writer_state_t) \* state, const float \_Complex \* x, size\_t x\_len) <br>_Convert and write a block of samples._  |
|  int | [**dp\_write\_blue\_header**](#function-dp_write_blue_header) (const char \* path, double fs, int sample\_type, int endian, double fc, double data\_start, size\_t total, int detached, double t0) <br>_Write a 512-byte BLUE type-1000 header to a file by path._  |




























## Detailed Description


A streaming writer over a FILE\* that serialises cf32 blocks into one of three on-disk file types, in the chosen wire sample type and byte order. The fourth file-type, SigMF, writes its samples as `raw` (into `<base>.sigmf-data`) and pairs with a sidecar `<base>.sigmf-meta` JSON from [**dp\_wfm\_sigmf\_meta\_json()**](wfm__writer__core_8h.md#function-dp_wfm_sigmf_meta_json).


A writer opened by PATH (dp\_wfm\_writer\_create) emits that sidecar itself, at close, so `sigmf` produces a readable pair with no further work — and for that reason it REQUIRES a path ending in `.sigmf-data`, since both halves of a SigMF capture are found by name. A writer opened on a FILE\* (dp\_wfm\_writer\_open) has no name to derive the sidecar's from, so the caller owns it — that is the path wfmgen and Composer take, and it is also how they attach their per-segment annotations.


The same mechanism keeps `raw` and `csv` interpretable. Both containers take `fs`, `fc` and `t0` at construction and have nowhere to store them, and until now simply discarded them — handing back a file that not even its author could interpret afterwards. A path-opened raw/CSV writer therefore gets a `<path>.sigmf-meta` sidecar too (`sidecar=false` opts out). It is SigMF-SHAPED, not a SigMF capture: the name is appended rather than swapped so it cannot collide with a real pair's metadata (see dp\_wfm\_meta\_path), and for CSV `core:datatype` names the value domain the samples were quantised to rather than a byte layout. BLUE gets none — its header already carries all three, and a second copy is only somewhere for them to drift.


Axes (orthogonal to the file type):
* sample\_type (wavegen order): 0 cf32, 1 cf64, 2 ci32, 3 ci16, 4 ci8. Integer types quantise full-scale ±1.0 (ci32 2^31-1, ci16 32767, ci8 127).
* endian: 0 little, 1 big (csv is text, so endian is ignored there).





```C++
// ..., fs, fc, total, t0 — 0.0 for t0 means "no capture time known",
// which leaves the BLUE timecode field unset rather than dating the
// capture to 1970.
dp_wfm_writer_state_t *w =
    dp_wfm_writer_open(fp, DP_WFM_FT_BLUE, 3, 0, 1e6, 2.4e9, 4096, 0.0);
dp_wfm_writer_write(w, iq, 4096);
dp_wfm_writer_close(w);   // patches the BLUE data_size from the actual count
```
 


    
## Public Types Documentation




### enum dp\_wfm\_filetype\_t 

_Output file type._ 
```C++
enum dp_wfm_filetype_t {
    DP_WFM_FT_RAW = 0,
    DP_WFM_FT_CSV = 1,
    DP_WFM_FT_BLUE = 2,
    DP_WFM_FT_SIGMF = 3
};
```




<hr>



### typedef dp\_wfm\_writer\_state\_t 

_Opaque writer handle (struct defined in wfm\_writer\_core.c)._ 
```C++
typedef struct dp_wfm_writer_state dp_wfm_writer_state_t;
```




<hr>
## Public Functions Documentation




### function dp\_wfm\_blue\_write\_hcb 

_Write a complete 512-byte BLUE/Platinum type-1000 Header Control Block._ 
```C++
int dp_wfm_blue_write_hcb (
    FILE * fp,
    int sample_type,
    int endian,
    double fs,
    double fc,
    double data_start,
    size_t total_samples,
    int detached,
    double t0_unix_sec
) 
```



Used for the `blue` file type — both attached (the writer calls this with `data_start = 512`, `detached = 0`, then streams the data after it) and detached (the caller writes the data to a separate `.det` file and this HCB to a `.hdr` file with `data_start = 0`, `detached = 1`). Every standard field is written; the header byte order follows `endian`.




**Parameters:**


* `fp` destination (binary). 
* `sample_type` wire type (wavegen order) → BLUE format char C{B,I,L,F,D}. 
* `endian` 0 little (`EEEI`) / 1 big (`IEEE`). 
* `fs` sample rate (Hz) → `xdelta = 1/fs`. A zero writes `xdelta = 0`, the header's own way of saying the rate is not known. 
* `fc` centre frequency (Hz). Type 1000 has no HCB field for it, so a non-zero value is written as an ASCII `FREQ=<value>` pair in the HCB keyword area. 
* `data_start` `data_start` field: 512 attached, 0 detached. 
* `total_samples` complex-sample count → `data_size`. 
* `detached` non-zero sets the HCB `detached` flag. 
* `t0_unix_sec` capture start in UNIX seconds → the `timecode` field at byte 56, converted to the J1950 epoch BLUE counts from. [**DP\_WFM\_TIMECODE\_UNSET**](wfm__time_8h.md#define-dp_wfm_timecode_unset) (0.0) leaves the field zero, which is what a reader tests for; it does not write 1970 (nor 1950). 



**Returns:**

0 on success, non-zero on a write error. 





        

<hr>



### function dp\_wfm\_sigmf\_meta\_json 

_Build a SigMF_ `.sigmf-meta` _JSON document for a generated capture._
```C++
char * dp_wfm_sigmf_meta_json (
    int sample_type,
    int endian,
    double fs,
    double fc,
    double t0_unix_sec,
    const dp_wfm_segment_t * segs,
    size_t n_segs
) 
```



`global` carries core:datatype (from sample\_type+endian, e.g. "ci16\_le"), core:version "1.0.0", a wfmgen description/author, and core:sample\_rate _if_ `fs` is non-zero. `captures` is a single capture at sample 0 / frequency `fc`, carrying core:datetime _if_ `t0_unix_sec` is set. `annotations` has one entry per composer segment — sample span, frequency edges (fc + freq ± bandwidth/2, bandwidth ≈ fs/sps for symbol/chip types), a core:label of the waveform type, and custom `wfmgen:*` parameters.


Both optional keys are OMITTED rather than defaulted when their input is unset. SigMF 1.0.0 requires only core:datatype and core:version in `global`, so an absent sample rate is legal — and it is the honest answer, where a fabricated one is a number a downstream tool will act on.




**Parameters:**


* `sample_type` wire type (wavegen order) — with `endian` this becomes core:datatype, e.g. `"ci16_le"`. 
* `endian` 0 little, 1 big. 
* `fs` sample rate (Hz). 0.0 means "not stated by the caller", and is then DERIVED from `segs` when they carry one and agree on it — the annotations below are already computed from each segment's own `fs`, so omitting `core:sample_rate` would withhold a rate this document demonstrably knows. Segments that disagree leave it unstated (no single rate is true of the stream), as does a NULL `segs`. A non-zero `fs` always wins: a caller rendering at a resampled rate is describing the FILE. 
* `fc` centre frequency (Hz) → `captures[0]["core:frequency"]`. 
* `t0_unix_sec` capture start in UNIX seconds, or [**DP\_WFM\_TIMECODE\_UNSET**](wfm__time_8h.md#define-dp_wfm_timecode_unset). Rendered as extended ISO 8601 (`core:datetime` requires the separators; doppler's filename stamps do not). 
* `segs` composer segments to annotate, or NULL for none. 
* `n_segs` number of entries in `segs`. 



**Returns:**

malloc'd JSON string (caller frees), or NULL on allocation failure. 





        

<hr>



### function dp\_wfm\_sigmf\_meta\_json\_ex 

[_**dp\_wfm\_sigmf\_meta\_json()**_](wfm__writer__core_8h.md#function-dp_wfm_sigmf_meta_json) _plus the two things a caller can add to it._
```C++
char * dp_wfm_sigmf_meta_json_ex (
    int sample_type,
    int endian,
    double fs,
    double fc,
    double t0_unix_sec,
    const dp_wfm_segment_t * segs,
    size_t n_segs,
    const char * extra_global_json,
    const char *const * annotations,
    size_t n_ann
) 
```



The same document, from the same code — this IS the implementation and [**dp\_wfm\_sigmf\_meta\_json()**](wfm__writer__core_8h.md#function-dp_wfm_sigmf_meta_json) is the call with both extras absent. It exists so an events sidecar ([**dp\_event\_log/dp\_event\_log\_core.h**](dp__event__log__core_8h.md)) is this emitter with annotations of its own, rather than a second builder free to spell `global` and `captures`, and their omit-when-unknown rules, differently.




**Parameters:**


* `sample_type` wire type (wavegen order) -&gt; `core:datatype`. 
* `endian` 0 little, 1 big. 
* `fs` sample rate (Hz); 0.0 derives from `segs` or is omitted  see [**dp\_wfm\_sigmf\_meta\_json()**](wfm__writer__core_8h.md#function-dp_wfm_sigmf_meta_json). 
* `fc` centre frequency (Hz) -&gt; `captures[0]`. 
* `t0_unix_sec` capture start, or [**DP\_WFM\_TIMECODE\_UNSET**](wfm__time_8h.md#define-dp_wfm_timecode_unset). 
* `segs` composer segments to annotate, or NULL for none. 
* `n_segs` number of entries in `segs`. 
* `extra_global_json` a JSON OBJECT whose members are merged into `global`, or NULL. A member replaces a key already there rather than duplicating it. Text that is not a JSON object is ignored. 
* `annotations` JSON object strings appended to `annotations` after the segments', or NULL. A string that does not parse as an object is skipped, not fatal. 
* `n_ann` number of entries in `annotations`. 



**Returns:**

malloc'd JSON string (caller frees), or NULL on allocation failure. 





        

<hr>



### function dp\_wfm\_writer\_add\_keyword 

_Attach a BLUE extended-header keyword (a tag/value pair)._ 
```C++
int dp_wfm_writer_add_keyword (
    dp_wfm_writer_state_t * w,
    const char * tag,
    char type,
    const void * value,
    size_t count
) 
```



Keywords are buffered and written as one block by [**dp\_wfm\_writer\_close()**](wfm__writer__core_8h.md#function-dp_wfm_writer_close), after the data — the layout BLUE §3.3 recommends for streaming, since the total data size is not known until the stream ends. `ext_start`/`ext_size` are patched into the HCB at the same time. Call as many times as you like, before or between writes; order is preserved, and duplicate tags are allowed (the format permits them).




**Parameters:**


* `w` an open BLUE writer (any other file type returns an error — only BLUE has an extended header). 
* `tag` NUL-terminated tag, 1..255 characters. Upper-case is strongly preferred: lower-case has limited support across the Midas baselines. 
* `type` element type code — `B`/`I`/`L`/`X` (8/16/32/64-bit integer), `F`/`D` (32/64-bit float), or `A` (ASCII string, variable length in keyword context). `O`/`P`/`N` are not permitted in keywords and are rejected. 
* `value` `count` elements in host byte order; for `A`, `count` characters (no NUL is written or required). 
* `count` element count; must be non-zero. 



**Returns:**

0 on success, non-zero if the file type is not BLUE, the arguments are invalid, or the buffer could not grow.



```C++
double fc = 1.2345e9;
dp_wfm_writer_add_keyword(w, "F_C", 'D', &fc, 1);
dp_wfm_writer_add_keyword(w, "COMMENT", 'A', "10 dB pad", 9);
dp_wfm_writer_close(w);   // keywords land after the data, HCB patched
```
 


        

<hr>



### function dp\_wfm\_writer\_annotate 

_Annotate the capture with a scene's sources: the SigMF sidecar close() writes gets one annotation per source per instance._ 
```C++
int dp_wfm_writer_annotate (
    dp_wfm_writer_state_t * state,
    const dp_wfm_compose_state_t * scene
) 
```



The rows come from the same builder `wfmgen` and `Composer.to_sigmf()` use ([**dp\_wfm\_sigmf\_meta\_json()**](wfm__writer__core_8h.md#function-dp_wfm_sigmf_meta_json)), with this writer's own sample type, rate, centre frequency and start, so the sidecar has one source for every field: a frequency edge is `fc + freq +- bandwidth/2` with THIS writer's `fc`. The scene is read at close, not here, because a data source's annotation is final only once it has been rendered. Its sample offsets index the scene's own samples, so write the scene's samples from the capture's first sample. A second call replaces the scene (doppler#2564).




**Parameters:**


* `state` a writer opened by path that writes a sidecar: `sigmf`, or `raw`/`csv` with its SigMF-shaped sidecar. 
* `scene` the composer whose samples this capture holds. It is read at close, so it must still be alive then: a C caller keeps it alive itself; the Python binding keeps a reference for you. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID for a NULL argument, a BLUE writer (its header has no annotations) or a writer with no sidecar (opened on a FILE\*, or with the sidecar turned off). 





        

<hr>



### function dp\_wfm\_writer\_clip\_fraction 

_Fraction (0..1) of I/Q components the integer quantizer saturated. Always 0 unless_ [_**dp\_wfm\_writer\_track\_clipping()**_](wfm__writer__core_8h.md#function-dp_wfm_writer_track_clipping) _was enabled._
```C++
double dp_wfm_writer_clip_fraction (
    const dp_wfm_writer_state_t * w
) 
```





**Parameters:**


* `w` The writer; NULL returns 0.0. 



**Returns:**

Clipped components / components quantised while tracking was on (one per sample for a real type, two for a complex one), 0.0 before any such write. Writes made with tracking off count in neither, so enabling it mid-stream measures only what follows. 





        

<hr>



### function dp\_wfm\_writer\_close 

_Flush, patch the BLUE data\_size from the actual count (if seekable), write any attached extended-header keywords, and free the writer (does not close the FILE\*)._ 
```C++
int dp_wfm_writer_close (
    dp_wfm_writer_state_t * w
) 
```



A writer from [**dp\_wfm\_writer\_create()**](wfm__writer__core_8h.md#function-dp_wfm_writer_create) owns its FILE and closes it here, then writes its SigMF / SigMF-shaped sidecar if it has one. The writer is freed whatever the status.


After a failed write the capture is finished all the same, as far as the disk allows: the samples in the file can be read, the BLUE header has their number, and the sidecar is written without annotations, or not at all if there is no room for it. Keywords of the extended header are left out. A CSV file opened by path is cut back to its last whole line; on a stream given to [**dp\_wfm\_writer\_open()**](wfm__writer__core_8h.md#function-dp_wfm_writer_open) the last line may be half a one.




**Parameters:**


* `w` The writer; NULL is a no-op returning 0. 



**Returns:**

0 on success, non-zero on a write/seek error (including any earlier failed write, or a failed sidecar), with `errno` from the first failure. 





        

<hr>



### function dp\_wfm\_writer\_create 

_Open a capture for writing._ 
```C++
dp_wfm_writer_state_t * dp_wfm_writer_create (
    const char * path,
    double fs,
    int file_type,
    int sample_type,
    int endian,
    double fc,
    size_t total,
    double headroom,
    double t0,
    bool sidecar
) 
```



Streams `complex64` blocks to disk in the chosen file type, wire sample type and byte order, quantising to full scale (±1.0) for the integer types. Finish with close(): a BLUE capture's `data_size` and extended header are only written there, so a capture that is never closed is incomplete.




**Parameters:**


* `path` where to write  a `str` or any `os.PathLike` from Python. For `file_type="sigmf"` this MUST end in `.sigmf-data`: a SigMF capture is a `<base>.sigmf-data` + `<base>.sigmf-meta` pair found by name, and close() writes the sidecar beside it. 
* `file_type` `"raw"` (headerless interleaved I/Q), `"csv"` (one `I,Q` line per sample), `"blue"` (self-describing X-Midas/REDHAWK type-1000) or `"sigmf"`. BLUE and SigMF record `fs`/`fc`/`t0` in the capture itself; raw and CSV have nowhere to put them and keep them in the `sidecar` instead. 
* `sample_type` wire type: `"cf32"`, `"cf64"`, `"ci32"`, `"ci16"` or `"ci8"`. The integer types quantise ±1.0 to full scale and can clip  see track\_clipping()/peak\_dbfs. 
* `endian` `"le"` or `"be"`; ignored for CSV, which is text. 
* `fs` sample rate (Hz), and REQUIRED  there is no default. BLUE stores it as `xdelta = 1/fs`, SigMF and the raw/CSV `sidecar` as `core:sample_rate`. Pass 0.0 to say the rate is not known: that writes `xdelta = 0` and omits `core:sample_rate`, where a defaulted value would have written a rate nobody supplied into a file that outlives the process. 
* `fc` centre frequency (Hz). BLUE records it as a `FREQ` keyword, SigMF as `captures[0]["core:frequency"]`, raw and CSV in the `sidecar`. 0.0 writes nothing, in every one of them  absent is how this library says "not
                   stated", which is what `Reader.fc_source` reports back. 
* `total` expected sample count, for the BLUE header; close() patches the real count, so 0 is fine when unknown. 
* `headroom` dB of output backoff (gain = 10^(-H/20)) applied before quantisation. A single scale, so it does not change any power ratio  only the absolute level. 0 is a bit-exact no-op. 
* `t0` capture start, seconds since the UNIX epoch. Optional where `fs` is required, because a capture with no wall-clock anchor is still readable and one with no rate is not. BLUE stores it as a J1950 timecode, SigMF as `captures[0]["core:datetime"]`, raw and CSV in the `sidecar`. 0.0 means unset and stays unset  it is never written as 1970. `Reader.t0` / `Reader.t0_source` read it back. 
* `sidecar` write a `<path>.sigmf-meta` JSON beside a `"raw"` or `"csv"` capture, recording the `fs`, `fc` and `t0` those containers have nowhere to keep. On by default: the caller already supplied the values at construction, and dropping them on the floor left a file nobody  its own author included  could interpret. Only what was actually stated is written; nothing is invented. It is SigMF-SHAPED, not a SigMF capture: the spec pairs `.sigmf-data`, so the name is APPENDED rather than swapped (`cap.raw` -&gt; `cap.raw.sigmf-meta`), which keeps it 1:1 with its data file and unable to collide with a real capture's metadata. Ignored for `"blue"` (its header already carries all three) and for `"sigmf"`, where the sidecar is half the capture and cannot be turned off. Pass false when an extra file beside the capture would break a downstream glob. 



**Returns:**

a writer, or NULL if the path cannot be opened for writing (or is a SigMF path not ending in `.sigmf-data`).



```C++
>>> import pathlib, tempfile
>>> import numpy as np
>>> from doppler.wfm import Reader, Writer
>>> tmp = tempfile.TemporaryDirectory()
>>> p = pathlib.Path(tmp.name) / "capture.blue"
>>> x = np.arange(1024, dtype=np.complex64) / 1024.0
>>> with Writer(p, file_type="blue", sample_type="cf32",
...             fs=2.4e6, fc=1.2e9) as w:
...     w.write(x)                              # samples in
...     w.add_keyword("COMMENT", "A", "demo")   # tag the header
1024
>>> p.exists()
True
>>> with Reader(p) as r:                    # everything round-trips
...     back = r.read(len(x))
...     r.fs, r.fc, r.num_samples, r.keywords["COMMENT"]
(2400000.0, 1200000000.0, 1024, 'demo')
>>> bool(np.array_equal(back, x))
True

A raw capture has nowhere to put `fs`/`fc`, so they go beside it:

>>> q = pathlib.Path(tmp.name) / "capture.raw"
>>> with Writer(q, fs=2.4e6, fc=1.2e9) as w:
...     w.write(x)
1024
>>> (q.parent / "capture.raw.sigmf-meta").exists()
True
>>> tmp.cleanup()
```
 


        

<hr>



### function dp\_wfm\_writer\_destroy 

_Finalise and free — the object binding's fallible destructor._ 
```C++
int dp_wfm_writer_destroy (
    dp_wfm_writer_state_t * state
) 
```



Identical to [**dp\_wfm\_writer\_close()**](wfm__writer__core_8h.md#function-dp_wfm_writer_close); the object shape (gh-541) generates a Python close() from this that raises when it returns non-zero, so the finaliser's status reaches the caller and out of a `with` block. C callers may use either name.




**Parameters:**


* `state` The writer; NULL is a no-op returning 0. 



**Returns:**

0 on success, non-zero on a write/seek error during finalisation. 





        

<hr>



### function dp\_wfm\_writer\_error 

_What a failed write has left of the capture, as a sentence._ 
```C++
const char * dp_wfm_writer_error (
    const dp_wfm_writer_state_t * state
) 
```



`errno` says why the write failed. This says what is in the file: the number of whole samples, which close() also puts into a BLUE header. CSV, an output that is no file, and a stream that was not empty at open() get no number.




**Parameters:**


* `state` The writer. 



**Returns:**

the sentence, or NULL as long as no write has failed. It belongs to the writer and is valid until close().



```C++
FILE *fp = tmpfile (); // or fopen ("cap.blue", "wb")
dp_wfm_writer_state_t *w
    = dp_wfm_writer_open (fp, DP_WFM_FT_BLUE, 3, 0, 1e6, 2.4e9, 0, 0.0);
float _Complex x[256] = { 0 };
if (dp_wfm_writer_write (w, x, 256) < 256)
  {
    perror ("cap.blue");            // why: No space left on device
    puts (dp_wfm_writer_error (w)); // what the file holds
  }
if (dp_wfm_writer_close (w) != 0)
  perror ("cap.blue"); // a small write fails only here
fclose (fp);
```
 


        

<hr>



### function dp\_wfm\_writer\_flush 

_Make written samples durable and observable, without finishing._ 
```C++
int dp_wfm_writer_flush (
    dp_wfm_writer_state_t * state
) 
```



Leaves the file on a sample boundary  write() emits whole samples, so a flush BETWEEN write calls is what lets a follower read the capture without meeting a partial one. Raises `OSError` if this or any earlier write failed; a capture is not complete until close().




**Parameters:**


* `state` The writer. 



**Returns:**

0 on success, -1 for a NULL writer, an earlier write error on the stream, or a failed fflush(), with `errno` from the first failure.



```C++
>>> import pathlib, tempfile
>>> import numpy as np
>>> from doppler.wfm import Reader, Writer
>>> tmp = tempfile.TemporaryDirectory()
>>> p = pathlib.Path(tmp.name) / "live.blue"
>>> w = Writer(p, file_type="blue", sample_type="ci16", fs=2.4e6)
>>> _ = w.write(np.zeros(16, dtype=np.complex64))
>>> w.flush()                    # the samples are on disk now
>>> Reader(p).read_follow(16).size
16
>>> w.close()
>>> tmp.cleanup()
```
 


        

<hr>



### function dp\_wfm\_writer\_get\_clip\_fraction 

_Fraction (0..1) of I/Q components that saturated: the_ `clip_fraction` _property, identical to_[_**dp\_wfm\_writer\_clip\_fraction()**_](wfm__writer__core_8h.md#function-dp_wfm_writer_clip_fraction) _._
```C++
double dp_wfm_writer_get_clip_fraction (
    const dp_wfm_writer_state_t * state
) 
```





**Parameters:**


* `state` The writer; NULL returns 0.0. 



**Returns:**

0.0 unless [**dp\_wfm\_writer\_track\_clipping()**](wfm__writer__core_8h.md#function-dp_wfm_writer_track_clipping) was enabled before writing. 





        

<hr>



### function dp\_wfm\_writer\_get\_clipped 

_Whether the integer quantizer saturated any component: the_ `clipped` _property._
```C++
bool dp_wfm_writer_get_clipped (
    const dp_wfm_writer_state_t * state
) 
```



Always tracked (no opt-in), and taken from the quantizer's own verdict rather than the peak, so -1.0 (exact on an integer type) does not count while +1.0 (one code past full scale) does. Always false for float wire types, which cannot clip.




**Parameters:**


* `state` The writer; NULL returns false. 



**Returns:**

true once any written component saturated. 





        

<hr>



### function dp\_wfm\_writer\_get\_peak\_dbfs 

_Largest per-axis magnitude written so far, in dBFS: the_ `peak_dbfs` _property._
```C++
double dp_wfm_writer_get_peak_dbfs (
    const dp_wfm_writer_state_t * state
) 
```



Full scale is 0 dBFS, so a value above 0 on an integer wire type means the capture clipped, and `ceil(peak_dbfs)` dB of headroom is the remedy.




**Parameters:**


* `state` The writer. 



**Returns:**

`20*log10( dp_wfm_writer_peak() )`, or -INFINITY before anything is written. 





        

<hr>



### function dp\_wfm\_writer\_open 

_Open a writer on an already-open stream._ 
```C++
dp_wfm_writer_state_t * dp_wfm_writer_open (
    FILE * fp,
    dp_wfm_filetype_t ft,
    int sample_type,
    int endian,
    double fs,
    double fc,
    size_t total_samples,
    double t0_unix_sec
) 
```





**Parameters:**


* `fp` destination (binary mode for raw/blue; text-safe for csv). 
* `ft` file type; SIGMF is treated as RAW here. 
* `sample_type` wire type (wavegen order); see file header. 
* `endian` 0 little, 1 big (ignored for csv). 
* `fs` sample rate (Hz) — BLUE xdelta = 1/fs. Pass 0.0 for "not known", which writes xdelta 0 and omits SigMF's core:sample\_rate rather than claiming a rate. 
* `fc` centre frequency (Hz). BLUE records it as a `FREQ` keyword — see dp\_wfm\_writer\_create; raw and CSV have nowhere to put it and drop it. 
* `total_samples` expected complex-sample count for the BLUE header (0 if unknown; close() patches the actual count when fp is seekable). 
* `t0_unix_sec` capture start, seconds since the UNIX epoch, or [**DP\_WFM\_TIMECODE\_UNSET**](wfm__time_8h.md#define-dp_wfm_timecode_unset) (0.0) if unknown. BLUE stores it as a J1950 timecode, SigMF as `core:datetime`; raw and CSV have nowhere to put it and drop it. A zero stays an unset field — it is never written as 1970. 



**Returns:**

Writer handle, or NULL on bad args / allocation. BLUE writes its 512-byte header here. 





        

<hr>



### function dp\_wfm\_writer\_peak 

_Largest per-axis magnitude max(\|I\|,\|Q\|) written so far (pre-clip, after gain; full-scale 1.0). &gt; 1.0 ⇒ integer output clipped; peak\_dBFS = 20\*log10(peak)._ 
```C++
double dp_wfm_writer_peak (
    const dp_wfm_writer_state_t * w
) 
```





**Parameters:**


* `w` The writer; NULL returns 0.0. 



**Returns:**

The peak, 0.0 before anything is written. 





        

<hr>



### function dp\_wfm\_writer\_set\_gain 

_Set the output gain (linear; default 1.0). For headroom H dB pass 10^(−H/20). Stored as float; applies to later writes only._ 
```C++
void dp_wfm_writer_set_gain (
    dp_wfm_writer_state_t * w,
    double gain
) 
```





**Parameters:**


* `w` The writer; NULL is a no-op. 
* `gain` Linear amplitude scale applied before quantization. 




        

<hr>



### function dp\_wfm\_writer\_track\_clipping 

_Enable the per-component clip_ _counter_ _(off by default; peak is always on). Only writes made after enabling are counted._
```C++
void dp_wfm_writer_track_clipping (
    dp_wfm_writer_state_t * state,
    int on
) 
```





**Parameters:**


* `state` The writer; NULL is a no-op. 
* `on` Non-zero to count clipped components, 0 to stop. 




        

<hr>



### function dp\_wfm\_writer\_write 

_Convert and write a block of samples._ 
```C++
size_t dp_wfm_writer_write (
    dp_wfm_writer_state_t * state,
    const float _Complex * x,
    size_t x_len
) 
```



Takes `complex64` at unit scale and emits it in the writer's wire type. Call as many times as you like; the capture is the concatenation.




**Parameters:**


* `state` The writer; NULL writes nothing and returns 0. 
* `x` Samples at unit full scale (±1.0 per axis), times the gain set by [**dp\_wfm\_writer\_set\_gain()**](wfm__writer__core_8h.md#function-dp_wfm_writer_set_gain) / `headroom`. 
* `x_len` Number of complex samples in `x`. 



**Returns:**

the number of samples the call took: `x_len` on success. Python raises `OSError` when a write failed (a full disk, a quota), with the system's reason, the file's name and how many samples the file holds; that can be less than the calls took, by what was still in a buffer. In C a failed write returns fewer, so the caller has to check it: `errno` says why, [**dp\_wfm\_writer\_error()**](wfm__writer__core_8h.md#function-dp_wfm_writer_error) what there is of the capture. The failure is final: no later call takes a sample.



```C++
>>> import pathlib, tempfile
>>> from doppler.wfm import Composer, Reader, Segment, Writer
>>> tmp = tempfile.TemporaryDirectory()
>>> p = pathlib.Path(tmp.name) / "capture.blue"
>>> x = Composer([Segment("qpsk", sps=8, num_samples=1024)]).compose()
>>> with Writer(p, file_type="blue", sample_type="ci16",
...             fs=2.4e6, fc=1.2e9) as w:
...     w.write(x)
1024
>>> r = Reader(p)
>>> r.fs, r.fc, r.num_samples
(2400000.0, 1200000000.0, 1024)
>>> r.close()
>>> tmp.cleanup()   # directory and contents removed
```
 


        

<hr>



### function dp\_write\_blue\_header 

_Write a 512-byte BLUE type-1000 header to a file by path._ 
```C++
int dp_write_blue_header (
    const char * path,
    double fs,
    int sample_type,
    int endian,
    double fc,
    double data_start,
    size_t total,
    int detached,
    double t0
) 
```



Opens `path` for writing (truncating it), writes the HCB through [**dp\_wfm\_blue\_write\_hcb()**](wfm__writer__core_8h.md#function-dp_wfm_blue_write_hcb), and closes it. The Python `write_blue_header` function raises when this returns non-zero.




**Parameters:**


* `path` Destination file; created or truncated. 
* `fs` Sample rate (Hz) -&gt; `xdelta = 1/fs`; 0.0 writes `xdelta = 0` (rate unknown). 
* `sample_type` Wire type (wavegen order; see the file header). 
* `endian` 0 little, 1 big. 
* `fc` Center frequency (Hz); non-zero adds a `FREQ` keyword in the HCB keyword area. 
* `data_start` `data_start` field: 512 attached, 0 detached. 
* `total` Complex-sample count -&gt; `data_size`. 
* `detached` Non-zero sets the HCB `detached` flag. 
* `t0` Capture start in UNIX seconds, or [**DP\_WFM\_TIMECODE\_UNSET**](wfm__time_8h.md#define-dp_wfm_timecode_unset) (0.0) to leave the timecode unset. 



**Returns:**

0 on success, -1 if the file cannot be opened, a write fails or the close fails. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm_writer/wfm_writer_core.h`

