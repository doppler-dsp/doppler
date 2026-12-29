

# File wfm\_frame.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_frame.h**](wfm__frame_8h.md)

[Go to the source code of this file](wfm__frame_8h_source.md)

_A frame's BIT layout, described once and read from both ends._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/pn/pn_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md) <br>_One field of a frame — a run of bits that appears on the wire._  |
| struct | [**dp\_wfm\_frame\_desc\_layout\_t**](structdp__wfm__frame__desc__layout__t.md) <br>_Where every field and every stage landed._  |
| struct | [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) <br>_A frame as a description: what is on the wire, and what covers it._  |
| struct | [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) <br>_The kernels an assembly runs, and whatever state they carry._  |
| struct | [**dp\_wfm\_frame\_rx\_t**](structdp__wfm__frame__rx__t.md) <br>_What_ [_**dp\_wfm\_frame\_check**_](wfm__frame_8h.md#function-dp_wfm_frame_check) _found, stage by stage._ |
| struct | [**dp\_wfm\_frame\_span\_t**](structdp__wfm__frame__span__t.md) <br>_A run of bits inside the assembled frame,_ `[first, first + n)` _._ |
| struct | [**dp\_wfm\_frame\_stage\_rx\_t**](structdp__wfm__frame__stage__rx__t.md) <br>_What undoing one stage found._  |
| struct | [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) <br>_A run of bits, however it is produced._  |
| struct | [**dp\_wfm\_stage\_op\_t**](structdp__wfm__stage__op__t.md) <br>_How one kind of stage actually transforms bits._  |
| struct | [**dp\_wfm\_stage\_t**](structdp__wfm__stage__t.md) <br>_One transform, and — the whole point — the fields it covers._  |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_wfm\_seq\_kind\_t**](#enum-dp_wfm_seq_kind_t)  <br>_Where a run of bits comes from._  |
| enum  | [**dp\_wfm\_stage\_kind\_t**](#enum-dp_wfm_stage_kind_t)  <br>_Stage kinds doppler itself names._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_wfm\_dsss\_desc\_chips**](#function-dp_wfm_dsss_desc_chips) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* ops, const uint8\_t \* acq\_code, size\_t acq\_len, size\_t acq\_reps, const uint8\_t \* data\_code, size\_t data\_len, uint8\_t \* out, size\_t max\_out) <br>_Build a two-code DSSS burst from a description: assemble, spread._  |
|  size\_t | [**dp\_wfm\_dsss\_desc\_chips\_data**](#function-dp_wfm_dsss_desc_chips_data) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* ops, const uint8\_t \* data, const uint8\_t \* acq\_code, size\_t acq\_len, size\_t acq\_reps, const uint8\_t \* data\_code, size\_t data\_len, uint8\_t \* out, size\_t max\_out) <br>_A DSSS burst over a data chunk: assemble, spread._  |
|  size\_t | [**dp\_wfm\_dsss\_desc\_nchips**](#function-dp_wfm_dsss_desc_nchips) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, size\_t acq\_len, size\_t acq\_reps, size\_t data\_len) <br>_Chip count of a DSSS burst built from a description._  |
|  size\_t | [**dp\_wfm\_field\_bits**](#function-dp_wfm_field_bits) (const char \* spec, uint8\_t \* out, size\_t max\_out, const char \*\* why) <br>_A Field's bits, straight from its text form. Returns the count._  |
|  size\_t | [**dp\_wfm\_field\_format**](#function-dp_wfm_field_format) (const [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md) \* field, char \* buf, size\_t cap) <br>_Write a field's canonical text form. Returns its length._  |
|  int | [**dp\_wfm\_field\_parse**](#function-dp_wfm_field_parse) (const char \* spec, [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md) \* field, uint8\_t \*\* owned, const char \*\* why) <br>_Read one Field from its text form._  |
|  size\_t | [**dp\_wfm\_field\_render**](#function-dp_wfm_field_render) (const [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md) \* f, uint8\_t \* out, size\_t max\_out) <br>_Write a field's bits: its sequence once, then repeated. Returns the count._  |
|  int | [**dp\_wfm\_frame\_add\_derived**](#function-dp_wfm_frame_add_derived) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const char \* name, size\_t bits) <br>_Append a named DERIVED field — one a stage will fill. Returns its index, or -1._  |
|  int | [**dp\_wfm\_frame\_add\_field**](#function-dp_wfm_frame_add_field) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const char \* name, const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* seq, size\_t reps) <br>_Append a named field. Returns its index, or -1._  |
|  int | [**dp\_wfm\_frame\_add\_stage**](#function-dp_wfm_frame_add_stage) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, uint32\_t kind, const char \* first, const char \* last) <br>_Append a stage covering_ `[first .. last]` _BY NAME. Returns its index, or -1._ |
|  int | [**dp\_wfm\_frame\_add\_stage\_at**](#function-dp_wfm_frame_add_stage_at) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, uint32\_t kind, unsigned first, unsigned n\_fields) <br>_Append a stage covering_ `n_fields` _fields from index_`first` _. Returns its index, or -1._ |
|  size\_t | [**dp\_wfm\_frame\_assemble**](#function-dp_wfm_frame_assemble) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* ops, uint8\_t \* out, size\_t max\_out) <br>_Materialise a description: run every field, then every stage._  |
|  size\_t | [**dp\_wfm\_frame\_assemble\_data**](#function-dp_wfm_frame_assemble_data) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* ops, const uint8\_t \* data, uint8\_t \* out, size\_t max\_out) <br>[_**dp\_wfm\_frame\_assemble**_](wfm__frame_8h.md#function-dp_wfm_frame_assemble) _, with a data field's bits supplied._ |
|  int | [**dp\_wfm\_frame\_check**](#function-dp_wfm_frame_check) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* ops, uint8\_t \* bits, [**dp\_wfm\_frame\_rx\_t**](structdp__wfm__frame__rx__t.md) \* rx) <br>_Undo a description's stages over a received frame, and report._  |
|  int | [**dp\_wfm\_frame\_desc\_crc\_ok**](#function-dp_wfm_frame_desc_crc_ok) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const uint8\_t \* rx\_bits) <br>_Check a received frame's CRC against any description that has one._  |
|  int | [**dp\_wfm\_frame\_desc\_data\_field**](#function-dp_wfm_frame_desc_data_field) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, size\_t \* bits) <br>_The data field: the one whose bits come from a data source._  |
|  int | [**dp\_wfm\_frame\_desc\_field**](#function-dp_wfm_frame_desc_field) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const uint8\_t \* rx\_bits, size\_t rx\_len, const char \* name, uint64\_t \* value, const char \*\* why) <br>_A named field's RECEIVED value: the receive mirror of_ [_**dp\_wfm\_frame\_add\_field**_](wfm__frame_8h.md#function-dp_wfm_frame_add_field) _, beside the check._ |
|  size\_t | [**dp\_wfm\_frame\_desc\_field\_bits**](#function-dp_wfm_frame_desc_field_bits) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const uint8\_t \* rx\_bits, size\_t rx\_len, const char \* name, uint8\_t \* out, size\_t max, const char \*\* why) <br>_A named field's received bits, for a field of any length._  |
|  size\_t | [**dp\_wfm\_frame\_desc\_gap**](#function-dp_wfm_frame_desc_gap) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_The gap a frame opens with, in bits._  |
|  int | [**dp\_wfm\_frame\_desc\_layout**](#function-dp_wfm_frame_desc_layout) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, [**dp\_wfm\_frame\_desc\_layout\_t**](structdp__wfm__frame__desc__layout__t.md) \* out) <br>_Derive every field offset, every stage span and both lengths._  |
|  int | [**dp\_wfm\_frame\_desc\_marker**](#function-dp_wfm_frame_desc_marker) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, uint8\_t \* marker, size\_t max, size\_t \* len, size\_t \* off, size\_t \* gap, const char \*\* why) <br>_The marker a receiver finds a frame by, and the gap ahead of it._  |
|  size\_t | [**dp\_wfm\_frame\_desc\_max\_bits**](#function-dp_wfm_frame_desc_max_bits) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_Bits of the longest frame a description can stand for._  |
|  size\_t | [**dp\_wfm\_frame\_desc\_min\_bits**](#function-dp_wfm_frame_desc_min_bits) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d) <br>_The bits of the shortest frame the description can have._  |
|  int | [**dp\_wfm\_frame\_desc\_resize**](#function-dp_wfm_frame_desc_resize) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, uint64\_t count, const char \*\* why) <br>_Give the data field the length a received count says._  |
|  int | [**dp\_wfm\_frame\_desc\_rx**](#function-dp_wfm_frame_desc_rx) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, uint8\_t \* sync, size\_t sync\_max, size\_t \* sync\_len, size\_t \* frame\_syms, const char \*\* why) <br>_What a receiver is told by a frame description: its sync word and its length._  |
|  int | [**dp\_wfm\_frame\_field\_index**](#function-dp_wfm_frame_field_index) (const [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const char \* name) <br>_Index of the field called_ `name` _, or -1._ |
|  int | [**dp\_wfm\_frame\_fixed**](#function-dp_wfm_frame_fixed) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* preamble, size\_t reps, const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* sync, const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* payload, int crc) <br>_Describe the common frame:_ `[preamble x reps | sync | payload | crc]` _._ |
|  [**dp\_wfm\_frame\_stage\_rx\_t**](structdp__wfm__frame__stage__rx__t.md) | [**dp\_wfm\_frame\_rx\_total**](#function-dp_wfm_frame_rx_total) (const [**dp\_wfm\_frame\_rx\_t**](structdp__wfm__frame__rx__t.md) \* rx) <br>_One frame's counts, summed over its stages._  |
|  int | [**dp\_wfm\_frame\_set\_count**](#function-dp_wfm_frame_set_count) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const char \* name, const char \* first, const char \* last, unsigned unit\_bits, int offset) <br>_Make a field the count of others: a length in the frame itself._  |
|  int | [**dp\_wfm\_frame\_set\_fixed**](#function-dp_wfm_frame_set_fixed) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const char \* name) <br>_Say that a field holds the described bits in every frame._  |
|  int | [**dp\_wfm\_frame\_set\_marker**](#function-dp_wfm_frame_set_marker) ([**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* d, const char \* name) <br>_Name the field a receiver finds the frame by._  |
|  int | [**dp\_wfm\_parse\_u64**](#function-dp_wfm_parse_u64) (const char \* p, size\_t n, uint64\_t \* v) <br>_Read an unsigned integer the way a Field's numbers are read._  |
|  size\_t | [**dp\_wfm\_seq\_bits**](#function-dp_wfm_seq_bits) (const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* s, uint8\_t \* out, size\_t max\_out) <br>_Write_ `s's` _bits, whatever produces them. Returns the count._ |
|  [**dp\_pn\_state\_t**](structdp__pn__state__t.md) \* | [**dp\_wfm\_seq\_pn\_create**](#function-dp_wfm_seq_pn_create) (const [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) \* s) <br>_The PN generator a_ DP\_WFM\_SEQ\_PN _sequence names, at its first bit. NULL if it names none._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WFM\_FIELD\_MAX\_BITS**](wfm__frame_8h.md#define-dp_wfm_field_max_bits)  `261120`<br>_Bits one Field may hold,_ `LEN * REPS` _; the grammar refuses more._ |
| define  | [**DP\_WFM\_FRAME\_CRC\_BITS**](wfm__frame_8h.md#define-dp_wfm_frame_crc_bits)  `16u`<br>_Bits of CRC-16-CCITT, when a frame carries one._  |
| define  | [**DP\_WFM\_FRAME\_MAX\_FIELDS**](wfm__frame_8h.md#define-dp_wfm_frame_max_fields)  `16`<br>_Fields one description may carry._  |
| define  | [**DP\_WFM\_FRAME\_MAX\_STAGES**](wfm__frame_8h.md#define-dp_wfm_frame_max_stages)  `8`<br>_Stages one description may carry._  |
| define  | [**DP\_WFM\_FRAME\_NAME\_MAX**](wfm__frame_8h.md#define-dp_wfm_frame_name_max)  `16`<br>_Bytes a field's name may use, NUL included._  |

## Detailed Description


One struct saying what a frame contains, used by the generator that builds it and by the measurer that scores it. The DSSS assembler already stated the reason it must be shared — it is "assembled in one place so TX and RX can
never drift" — and this generalises that from one waveform to all of them: `dp_wfm_dsss_desc_chips()` assembles a description and spreads it, rather than carrying a second copy of the layout.


### It describes BITS



Not chips, not samples, not levels. Spreading, pulse shaping, oversampling, carrier and SNR layer above and stay `wfm_synth`'s job. That boundary is what lets one descriptor serve an unspread BPSK stream and a two-code DSSS burst alike.



### Every field is a sequence, and the generators already exist



The preamble, the sync word and the payload are all `dp_wfm_seq_t`, so "a
Gold sync" is a configuration rather than a feature, and `dp_pn_create()` / `dp_gold_create()` stay the only implementations of those sequences.


**The generated kinds are the ones that matter.** A literal array is what a caller with real data has; a PN or Gold descriptor is a handful of numbers a receiver can REGENERATE, which is what makes a long-record BER practical — truth for a million-symbol run without a million-symbol array, and a capture reproducible from its metadata alone.



### The CRC is the one we already have



`dp_crc16_ccitt()`, over the payload only, MSB-first — the `DP_WFM_STAGE_CRC16` stage, and the `crc` flag of `dp_wfm_frame_fixed()`. A second CRC would be a wire-format decision and nothing is asking for one.




**See also:** docs/design/rx-test.md section 7 




    
## Public Types Documentation




### enum dp\_wfm\_seq\_kind\_t 

_Where a run of bits comes from._ 
```C++
enum dp_wfm_seq_kind_t {
    DP_WFM_SEQ_LITERAL = 0,
    DP_WFM_SEQ_PN = 1,
    DP_WFM_SEQ_GOLD = 2,
    DP_WFM_SEQ_DOTTED = 3,
    DP_WFM_SEQ_DATA = 4
};
```




<hr>



### enum dp\_wfm\_stage\_kind\_t 

_Stage kinds doppler itself names._ 
```C++
enum dp_wfm_stage_kind_t {
    DP_WFM_STAGE_CRC16 = 0,
    DP_WFM_STAGE_RS = 1,
    DP_WFM_STAGE_RANDOMISE = 2,
    DP_WFM_STAGE_CONV = 3,
    DP_WFM_STAGE_INTERLEAVE = 4,
    DP_WFM_STAGE_BCH = 5,
    DP_WFM_STAGE_USER = 0x1000u
};
```



**A stage's kind is an open `uint32_t`, not this enumeration.** These are the values doppler has allocated; a caller allocates its own from DP\_WFM\_STAGE\_USER upward and supplies the kernel through [**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md). That is the difference between a description a caller can extend and a fixed menu — and a closed enum here would make "a mission that is not CCSDS" a pull request against this header rather than a configuration, which is the opposite of the point.


The value is only ever a lookup key. Nothing in this component switches on it exhaustively, so an unrecognised kind is not undefined behaviour: it finds no kernel and the assembly is REFUSED, which is the honest answer and is the same one a declared-but-unsupplied stage already gets. 


        

<hr>
## Public Functions Documentation




### function dp\_wfm\_dsss\_desc\_chips 

_Build a two-code DSSS burst from a description: assemble, spread._ 
```C++
size_t dp_wfm_dsss_desc_chips (
    const dp_wfm_frame_desc_t * d,
    const dp_wfm_frame_ops_t * ops,
    const uint8_t * acq_code,
    size_t acq_len,
    size_t acq_reps,
    const uint8_t * data_code,
    size_t data_len,
    uint8_t * out,
    size_t max_out
) 
```



 The only spreader: a common DSSS burst is this with a description from [**dp\_wfm\_frame\_fixed**](wfm__frame_8h.md#function-dp_wfm_frame_fixed), and a coded one is this with a coded one.


\*\*The preamble is not a field of `d`, by design.\*\* It is unmodulated, unspread and uncoded, because it is the coherent pull-in target a receiver correlates raw chips against; a stage covering "the whole
frame" therefore covers everything that is spread and not the preamble. That is the one place a DSSS burst's description differs from any other source's, and it is why this function takes the preamble separately.


A stage whose kernel `ops` does not supply makes the assembly fail and the burst is REFUSED — never transmitted with the stage quietly missing, which would produce a waveform that decodes against itself and syncs to nothing.




**Parameters:**


* `d` description of the spread frame. 
* `ops` kernels beyond the built-in CRC; may be NULL. 
* `acq_code` preamble chips (0/1); NULL when there is no preamble. 
* `acq_len` preamble length in chips. 
* `acq_reps` preamble repetitions. 
* `data_code` spreading code (0/1), length `data_len`. 
* `data_len` chips per frame bit. 
* `out` receives the burst, one chip per byte. 
* `max_out` capacity of `out`; must be at least [**dp\_wfm\_dsss\_desc\_nchips**](wfm__frame_8h.md#function-dp_wfm_dsss_desc_nchips). 



**Returns:**

chips written, or 0 if the geometry is refused, a stage has no kernel, or `max_out` is too small. 





        

<hr>



### function dp\_wfm\_dsss\_desc\_chips\_data 

_A DSSS burst over a data chunk: assemble, spread._ 
```C++
size_t dp_wfm_dsss_desc_chips_data (
    const dp_wfm_frame_desc_t * d,
    const dp_wfm_frame_ops_t * ops,
    const uint8_t * data,
    const uint8_t * acq_code,
    size_t acq_len,
    size_t acq_reps,
    const uint8_t * data_code,
    size_t data_len,
    uint8_t * out,
    size_t max_out
) 
```



This is to [**dp\_wfm\_dsss\_desc\_chips**](wfm__frame_8h.md#function-dp_wfm_dsss_desc_chips) what [**dp\_wfm\_frame\_assemble\_data**](wfm__frame_8h.md#function-dp_wfm_frame_assemble_data) is to [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble)  the same burst as [**dp\_wfm\_dsss\_desc\_chips**](wfm__frame_8h.md#function-dp_wfm_dsss_desc_chips), with the description's `data:LEN` field filled from `data` rather than refused. A data source on a dsss source builds one burst per chunk through this, at each burst boundary (payload-data-source.md). [**dp\_wfm\_dsss\_desc\_chips**](wfm__frame_8h.md#function-dp_wfm_dsss_desc_chips) is this with `data` NULL, so there is one spreader.




**Parameters:**


* `d` description of the spread frame. 
* `ops` kernels beyond the built-in CRC; may be NULL. 
* `data` the `data:LEN` field's bits (0/1), one per byte, as many as the layout gives the field; NULL when the description has no data field. 
* `acq_code` preamble chips (0/1); NULL when there is no preamble. 
* `acq_len` preamble length in chips. 
* `acq_reps` preamble repetitions. 
* `data_code` spreading code (0/1), length `data_len`. 
* `data_len` chips per frame bit. 
* `out` receives the burst, one chip per byte. 
* `max_out` capacity of `out`; must be at least [**dp\_wfm\_dsss\_desc\_nchips**](wfm__frame_8h.md#function-dp_wfm_dsss_desc_nchips). 



**Returns:**

chips written, or 0 if the geometry is refused, a stage has no kernel, a data field has no `data`, or `max_out` is too small.



```C++
#include <doppler/wfm/wfm_frame.h>

int
main (void)
{
  dp_wfm_frame_desc_t d;
  const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 2 };
  dp_wfm_frame_fixed (&d, NULL, 0, NULL, &data, 0); // [data:2]
  const uint8_t chunk[2] = { 0, 1 }, code[3] = { 1, 1, 0 };
  uint8_t       out[6];
  // each data bit spreads the code: 0 sends it, 1 inverts it
  if (dp_wfm_dsss_desc_chips_data (&d, NULL, chunk, NULL, 0, 0, code, 3,
                                   out, sizeof out)
          != 6
      || out[0] != 1 || out[2] != 0 || out[3] != 0 || out[5] != 1)
    return 1;
  // with no chunk, the data field is refused
  return dp_wfm_dsss_desc_chips_data (&d, NULL, NULL, NULL, 0, 0, code, 3,
                                      out, sizeof out)
         != 0;
}
```
 


        

<hr>



### function dp\_wfm\_dsss\_desc\_nchips 

_Chip count of a DSSS burst built from a description._ 
```C++
size_t dp_wfm_dsss_desc_nchips (
    const dp_wfm_frame_desc_t * d,
    size_t acq_len,
    size_t acq_reps,
    size_t data_len
) 
```



`acq_len * acq_reps + out_bits * data_len`, where `out_bits` is what leaves the description's last emitting stage — so an inner code that doubles the frame doubles the burst, and nothing here restates the arithmetic the layout already did.




**Parameters:**


* `d` the description of everything that gets SPREAD. 
* `acq_len` preamble code length in chips (0 = no preamble). 
* `acq_reps` preamble repetitions. 
* `data_len` spreading-code length, i.e. chips per frame bit. 



**Returns:**

burst chips, or 0 if the description is refused, or it has bits and `data_len` is 0, or there is nothing to transmit, or the chip count does not fit a size\_t (every product and sum is checked, #3321). 





        

<hr>



### function dp\_wfm\_field\_bits 

_A Field's bits, straight from its text form. Returns the count._ 
```C++
size_t dp_wfm_field_bits (
    const char * spec,
    uint8_t * out,
    size_t max_out,
    const char ** why
) 
```



[**dp\_wfm\_field\_parse**](wfm__frame_8h.md#function-dp_wfm_field_parse), then [**dp\_wfm\_field\_render**](wfm__frame_8h.md#function-dp_wfm_field_render), with the literal's storage released before returning — the one door from the text a person writes to the bits every object takes. With `out` NULL it only SIZES: it returns how many bits the field is, which is what a caller allocates before the second call.




**Parameters:**


* `spec` NUL-terminated text, as [**dp\_wfm\_field\_parse**](wfm__frame_8h.md#function-dp_wfm_field_parse) reads it. 
* `out` receives the bits, one per byte; NULL to size. 
* `max_out` capacity of `out` in bits; ignored when `out` is NULL. 
* `why` optional; as [**dp\_wfm\_field\_parse**](wfm__frame_8h.md#function-dp_wfm_field_parse), plus "the output
                is smaller than the field" and, for `data:LEN`, that its bits come from the frame's data source. 



**Returns:**

the field's length in bits (repetitions included), or 0 on a refusal. A Field is never empty, so 0 is unambiguous. **Every text the grammar accepts renders, except `data:LEN`**, which has no bits of its own and is refused, sizing or rendering: the parser refuses what a generator could not build (a 1-bit register with no POLY, a number wider than REG), so the sizing call's answer is what the rendering call writes, given room.



```C++
uint8_t b[124];
size_t  n = dp_wfm_field_bits ("pn:31:5*4", NULL, 0, NULL);   // 124
dp_wfm_field_bits ("pn:31:5*4", b, n, NULL);
```
 


        

<hr>



### function dp\_wfm\_field\_format 

_Write a field's canonical text form. Returns its length._ 
```C++
size_t dp_wfm_field_format (
    const dp_wfm_field_t * field,
    char * buf,
    size_t cap
) 
```



The ONLY writer of the grammar, and the inverse of [**dp\_wfm\_field\_parse**](wfm__frame_8h.md#function-dp_wfm_field_parse). Parsing what this writes gives back the same field, for every field it accepts. The form is canonical, so two equal fields print identically:



* a literal prints as `0x…` hex when its length is a multiple of 4, and as `0`/`1` digits otherwise;
* a generator prints only what differs from its defaults — a zero seed or poly is omitted unless a later number needs its position, and `galois` is never written;
* `*REPS` appears only when `reps > 1`.






**Parameters:**


* `field` the field. A derived field has no text form and is refused. 
* `buf` receives the text and a NUL; may be NULL to size it. 
* `cap` capacity of `buf` in bytes, NUL included. 



**Returns:**

the length WITHOUT the NUL, whether or not it fit — so a `buf == NULL` call sizes the buffer — or 0 for a field with no text form. Nothing is written unless all of it fits.



```C++
char s[64];
dp_wfm_field_format (&f, s, sizeof s);   // "pn:31:5*4"
```
 


        

<hr>



### function dp\_wfm\_field\_parse 

_Read one Field from its text form._ 
```C++
int dp_wfm_field_parse (
    const char * spec,
    dp_wfm_field_t * field,
    uint8_t ** owned,
    const char ** why
) 
```



The ONLY reader of the grammar every text face shares — the CLI, a JSON scene and `field_bits()` in Python all call this, and none restates it (docs/design/frame-description.md §F.1):



```C++
field  := seq [ "*" REPS ]                       REPS >= 1
seq    := bin | hex | pn | gold | dotted
bin    := [01]+
hex    := "0x" [0-9A-Fa-f]+                       4 bits a digit, MSB first
pn     := "pn:" LEN ":" REG [":" SEED [":" POLY]] [":" LFSR]
gold   := "gold:" LEN ":" REG ":" TA ":" SA ":" TB ":" SB
dotted := "dotted:" LEN
LFSR   := "galois" | "fibonacci"                  default galois
```



A number is decimal, or hex after `0x`, and must be consumed WHOLE: `12abc`, `-1`, `5` and an empty field (`pn::10`) are refused, not read as far as they go. A leading `0` is decimal, never octal. `LEN` is the output length and must be &gt; 0; `REG` is the register width, 1..64. A `pn` with no `POLY` means the maximal-length polynomial for its register, so a register that has none (width 1) is refused unless a `POLY` is given. `LEN * REPS` is at most [**DP\_WFM\_FIELD\_MAX\_BITS**](wfm__frame_8h.md#define-dp_wfm_field_max_bits), and the refusal names that number: a longer run is a stream, not a Field. A `0`/`1` string with any other character in it is refused rather than filtered, because a typo that quietly shortens a sync word syncs to nothing and fails nowhere.


`data:LEN` parses to a DP\_WFM\_SEQ\_DATA field: LEN bits per frame, drawn from the frame's data source, so the description knows its length and never its bits. `LEN` must be &gt; 0 and nothing may follow it (docs/design/payload-data-source.md).




**Parameters:**


* `spec` NUL-terminated text. 
* `field` receives the field: `name` empty, `derived_by` 0, `reps` as written (1 when absent). Untouched on refusal. 
* `owned` receives the allocated bit array of a LITERAL field, which `field->seq.bits` points into and the caller must `free()`; NULL for a generated kind. Untouched on refusal. 
* `why` optional; receives a STATIC sentence naming the cause of a refusal, NULL on success. Never freed. 



**Returns:**

[**DP\_OK**](clib__common_8h.md#define-dp_ok), or [**DP\_ERR\_INVALID**](clib__common_8h.md#define-dp_err_invalid) for text outside the grammar. A literal's storage is at most four times the spec's length, so it is allocated with the abort-on-OOM helper.



```C++
dp_wfm_field_t f;
uint8_t    *owned;
const char *why;
if (dp_wfm_field_parse ("pn:31:5*4", &f, &owned, &why) != DP_OK)
  fprintf (stderr, "error: %s\n", why);
// f.seq.kind == DP_WFM_SEQ_PN, f.seq.len == 31, f.seq.reg_bits == 5,
// f.reps == 4, owned == NULL
```
 


        

<hr>



### function dp\_wfm\_field\_render 

_Write a field's bits: its sequence once, then repeated. Returns the count._ 
```C++
size_t dp_wfm_field_render (
    const dp_wfm_field_t * f,
    uint8_t * out,
    size_t max_out
) 
```



The one place a field's REPETITION is expanded, used by [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble) for every caller-supplied field and by [**dp\_wfm\_field\_bits**](wfm__frame_8h.md#function-dp_wfm_field_bits) for a field given as text. A repetition is the same bits again, never fresh ones: a generated field that drew new bits per repetition would not be a periodic acquisition target, and coherent integration across the repetitions would be void.




**Parameters:**


* `f` the field; `reps == 0` means one. A DERIVED field has no source of its own and is refused. 
* `out` receives `f->seq.len * reps` bits, one per byte. 
* `max_out` capacity of `out` in bits. 



**Returns:**

bits written, or 0 if the field is derived, empty, larger than `max_out`, a data field (its bits are its data source's), or its sequence cannot be built. On 0, `out` may have been partly written.



```C++
dp_wfm_field_t f;
uint8_t    *owned;
uint8_t     b[124];
dp_wfm_field_parse ("pn:31:5*4", &f, &owned, NULL);
dp_wfm_field_render (&f, b, sizeof b);   // 124: one period, then 3 copies
free (owned);   // NULL for a generated field; a literal's bits otherwise
```
 


        

<hr>



### function dp\_wfm\_frame\_add\_derived 

_Append a named DERIVED field — one a stage will fill. Returns its index, or -1._ 
```C++
int dp_wfm_frame_add_derived (
    dp_wfm_frame_desc_t * d,
    const char * name,
    size_t bits
) 
```



A field with a declared length and no source: a CRC trailer, a block of R-S check symbols. Its producer is wired by [**dp\_wfm\_frame\_add\_stage**](wfm__frame_8h.md#function-dp_wfm_frame_add_stage), not named here, because a stage does not exist yet when the field it derives is appended — fields are ordered by POSITION and stages by APPLICATION, and this is where those two orders meet.




**Parameters:**


* `d` the description. 
* `name` the field's name, or NULL/"" for anonymous. 
* `bits` its length, which its stage decides and the caller states. 



**Returns:**

the new field's index, or -1 on NULL, a full description, a zero `bits`, or a name already taken. A width is not bounded here: the layout refuses a description whose sums wrap (#3321). 





        

<hr>



### function dp\_wfm\_frame\_add\_field 

_Append a named field. Returns its index, or -1._ 
```C++
int dp_wfm_frame_add_field (
    dp_wfm_frame_desc_t * d,
    const char * name,
    const dp_wfm_seq_t * seq,
    size_t reps
) 
```



The building half of the description, and the reason a name is worth carrying: a caller says what a field IS rather than counting positions, and the stage that covers it says so by name too.




**Parameters:**


* `d` the description; appended in wire order. 
* `name` the field's name, or NULL/"" to leave it anonymous. 
* `seq` where the bits come from; copied by value, so the LITERAL kind still borrows the caller's array and the caller still owns it for as long as `d` is used. 
* `reps` repetitions of `seq`, verbatim; 0 means one. 



**Returns:**

the new field's index, or -1 if `d` or `seq` is NULL, the description is full, or `name` is already taken. It also refuses a field whose bits, `seq->len * max(reps, 1)`, do not fit a size\_t: such a value has no size to hold it (#3321). Nothing tighter is applied here. The Field TEXT grammar's bound ([**DP\_WFM\_FIELD\_MAX\_BITS**](wfm__frame_8h.md#define-dp_wfm_field_max_bits)) is for text; a frame is as long as the layout can sum, and the layout refuses a wrap. 





        

<hr>



### function dp\_wfm\_frame\_add\_stage 

_Append a stage covering_ `[first .. last]` _BY NAME. Returns its index, or -1._
```C++
int dp_wfm_frame_add_stage (
    dp_wfm_frame_desc_t * d,
    uint32_t kind,
    const char * first,
    const char * last
) 
```



The cover is the whole point of the representation and this is the form that reads: `add_stage(d, DP_WFM_STAGE_CRC16, "payload", "crc")` says what three integers used to.


**It wires a derived field's producer for you**, and that is applying an invariant rather than adding one: [**dp\_wfm\_frame\_desc\_layout**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout) already refuses a description whose derived field is not the LAST of its producing stage's cover, so a field with a declared length and no source sitting at the end of this cover has exactly one possible producer. It is wired here so a caller cannot state it a second, different way.




**Parameters:**


* `d` the description. 
* `kind` a [**dp\_wfm\_stage\_kind\_t**](wfm__frame_8h.md#enum-dp_wfm_stage_kind_t) value, or a caller's own from DP\_WFM\_STAGE\_USER up. 
* `first` name of the first field covered. 
* `last` name of the last field covered; may equal `first`. 



**Returns:**

the new stage's index, or -1 on NULL, a full description, a name neither field carries, or `last` before `first`. 





        

<hr>



### function dp\_wfm\_frame\_add\_stage\_at 

_Append a stage covering_ `n_fields` _fields from index_`first` _. Returns its index, or -1._
```C++
int dp_wfm_frame_add_stage_at (
    dp_wfm_frame_desc_t * d,
    uint32_t kind,
    unsigned first,
    unsigned n_fields
) 
```



The index form of [**dp\_wfm\_frame\_add\_stage**](wfm__frame_8h.md#function-dp_wfm_frame_add_stage), which resolves its two names and calls this. Both wire a derived field's producer the same way, by the one rule stated there, so a caller counting fields and a caller naming them build the same description.




**Parameters:**


* `d` the description. 
* `kind` a [**dp\_wfm\_stage\_kind\_t**](wfm__frame_8h.md#enum-dp_wfm_stage_kind_t) value, or a caller's own. 
* `first` index of the first field covered. 
* `n_fields` fields covered; 0 means the stage does not run. 



**Returns:**

the new stage's index, or -1 on NULL or a full description. A cover past the fields is not refused here: the layout judges it. 





        

<hr>



### function dp\_wfm\_frame\_assemble 

_Materialise a description: run every field, then every stage._ 
```C++
size_t dp_wfm_frame_assemble (
    const dp_wfm_frame_desc_t * d,
    const dp_wfm_frame_ops_t * ops,
    uint8_t * out,
    size_t max_out
) 
```



Fields are written in wire order, then each stage is applied over the span [**dp\_wfm\_frame\_desc\_layout**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout) gave it — over that span and no other, which is the whole content of the coverage table a standard's framing turns out to be.




**Parameters:**


* `d` the description. 
* `ops` kernels for the stage kinds beyond the built-in CRC; may be `NULL` when there are none. 
* `out` receives the unpacked output, one bit per byte. 
* `max_out` capacity of `out` in bits; must be at least the layout's `out_bits`. 



**Returns:**

The bits written, or 0 if the description is refused, a stage has no kernel or one that does not match its declared rate (`emit_num` and `emit_den` are set exactly when the kernel has an `emit`), a field cannot be built, or `max_out` is too small — in which case `out` is untouched. 





        

<hr>



### function dp\_wfm\_frame\_assemble\_data 

[_**dp\_wfm\_frame\_assemble**_](wfm__frame_8h.md#function-dp_wfm_frame_assemble) _, with a data field's bits supplied._
```C++
size_t dp_wfm_frame_assemble_data (
    const dp_wfm_frame_desc_t * d,
    const dp_wfm_frame_ops_t * ops,
    const uint8_t * data,
    uint8_t * out,
    size_t max_out
) 
```



A DP\_WFM\_SEQ\_DATA field has no bits of its own: they are one chunk of the frame's data source, drawn per frame ([**wfm/wfm\_data.h**](wfm__data_8h.md)). This writes `data` at the data field's offset and then runs every stage, so a stage covering the payload  a CRC, an outer code  covers THIS frame's chunk. [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble) is this with `data` NULL.




**Parameters:**


* `d` the description; at most one data field (the layout refuses two). 
* `ops` as [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble). 
* `data` the data field's bits, `LEN * REPS` of them, one per byte, as `dp_wfm_data_next()` writes them; ignored when `d` has no data field, and required when it has one. 
* `out` as [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble). 
* `max_out` as [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble). 



**Returns:**

the bits written, or 0 as [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble), and also when `d` has a data field and `data` is NULL.



```C++
const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
dp_wfm_frame_desc_t d;
dp_wfm_frame_fixed (&d, NULL, 0, NULL, &data, 1); // [data:24 | crc16]
uint8_t chunk[24] = { 1, 0, 1, 1 }, frame[40];
// the chunk at the data field's offset, then a CRC-16 over it
if (dp_wfm_frame_assemble_data (&d, NULL, chunk, frame, sizeof frame)
        != 40
    || frame[0] != 1 || frame[1] != 0)
  return 1;
// with no chunk, the data field is refused, as by dp_wfm_frame_assemble
if (dp_wfm_frame_assemble_data (&d, NULL, NULL, frame, sizeof frame) != 0)
  return 1;
```
 


        

<hr>



### function dp\_wfm\_frame\_check 

_Undo a description's stages over a received frame, and report._ 
```C++
int dp_wfm_frame_check (
    const dp_wfm_frame_desc_t * d,
    const dp_wfm_frame_ops_t * ops,
    uint8_t * bits,
    dp_wfm_frame_rx_t * rx
) 
```



The receive mirror of [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble), reading the same description — so the two cannot disagree about which stage covered what, which is the failure the whole representation exists to prevent. Stages are reversed in the OPPOSITE order to the one they were applied in, each over the span the layout gives it.


**This is what makes a truth-free frame error rate possible on a coded link, and it is a strictly better detector than a CRC.** A CRC says one bit: right or wrong. An outer code says _how much repair it took_ — `ok == units` with a rising `symbols` is margin being spent, visible before it is lost. A caller wanting only good frames compares `ok` with `units`; one doing accounting reads the rest.


It begins AFTER the inner code and after frame synchronisation, for the reason `ccsds_tm_frame.h` gives at length: a Viterbi is streaming and emits its decisions `depth` bits late, so the bits of one frame are not a function of that frame's symbols alone, and the marker that says where a frame starts is only readable once the inner code is undone. A stage with no `undo` kernel is reported as **not checked**, never as passed.




**Parameters:**


* `d` the description the bits are laid out by. 
* `ops` kernels for the stage kinds beyond the built-in CRC; may be `NULL`. 
* `bits` the layout's `frame_bits` received bits, one per byte, CORRECTED IN PLACE by any stage that repairs. 
* `rx` receives the per-stage outcome; may be `NULL`. 



**Returns:**

1 when every stage that was checked came out good, 0 when one did not, or -1 if the description is refused. **A description with nothing that verifies returns -1**, not 1, and a randomizer or an interleaver verifies nothing: its stage is undone and reports 0 units. "Carries no check" and "the check passed" are different answers, and an FER that conflated them would score every unprotected frame as perfect. 





        

<hr>



### function dp\_wfm\_frame\_desc\_crc\_ok 

_Check a received frame's CRC against any description that has one._ 
```C++
int dp_wfm_frame_desc_crc_ok (
    const dp_wfm_frame_desc_t * d,
    const uint8_t * rx_bits
) 
```



**This is what makes a truth-free frame error rate possible.** It needs the description and the received bits and no payload truth at all — so it works on a real capture, and unlike a self-referenced EVM or a blind M2M4 it still catches a false lock, because a rotated constellation fails the check rather than looking clean. What the CRC protects is everything its stage covers except the trailer that stage derived — read back from the same rule the assembler writes by, so the two cannot disagree about where the trailer is.




**Parameters:**


* `d` the description the bits are laid out by. 
* `rx_bits` received bits, the layout's `frame_bits` of them. 



**Returns:**

1 pass, 0 fail, -1 if the description carries no CRC stage (or on NULL). The three are distinct on purpose: an FER that read "carries no check" as "the check failed" would count every unprotected frame as an error. 





        

<hr>



### function dp\_wfm\_frame\_desc\_data\_field 

_The data field: the one whose bits come from a data source._ 
```C++
int dp_wfm_frame_desc_data_field (
    const dp_wfm_frame_desc_t * d,
    size_t * bits
) 
```





**Parameters:**


* `d` the description. 
* `bits` receives the bits it takes for one frame, `LEN * REPS`: how much data one [**dp\_wfm\_frame\_assemble\_data()**](wfm__frame_8h.md#function-dp_wfm_frame_assemble_data) reads. 0 without a data field; may be NULL. 



**Returns:**

the field's index, or -1 without one. 





        

<hr>



### function dp\_wfm\_frame\_desc\_field 

_A named field's RECEIVED value: the receive mirror of_ [_**dp\_wfm\_frame\_add\_field**_](wfm__frame_8h.md#function-dp_wfm_frame_add_field) _, beside the check._
```C++
int dp_wfm_frame_desc_field (
    const dp_wfm_frame_desc_t * d,
    const uint8_t * rx_bits,
    size_t rx_len,
    const char * name,
    uint64_t * value,
    const char ** why
) 
```



The description already locates every field ([**dp\_wfm\_frame\_field\_index**](wfm__frame_8h.md#function-dp_wfm_frame_field_index), [**dp\_wfm\_frame\_desc\_layout**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout)); this reads one out of `rx_bits` as an unsigned integer, MOST significant bit first, the order the assembler writes a field in. So a field reads back as the integer whose bits it was given, and a caller reading a header field needs no parser of its own (docs/design/ frame-description.md, "RB. Reading a field back").


A DERIVED field (a CRC trailer) reads as received, not recomputed: the verdict on it is [**dp\_wfm\_frame\_desc\_crc\_ok**](wfm__frame_8h.md#function-dp_wfm_frame_desc_crc_ok)'s. The read checks nothing, so a header is readable on a frame whose CRC failed. Read after [**dp\_wfm\_frame\_check**](wfm__frame_8h.md#function-dp_wfm_frame_check) for the repaired value.




**Parameters:**


* `d` the description `rx_bits` is laid out by. 
* `rx_bits` received bits in the FRAME's layout, one per byte (the LSB is read): the bits [**dp\_wfm\_frame\_check**](wfm__frame_8h.md#function-dp_wfm_frame_check) and [**dp\_wfm\_frame\_desc\_crc\_ok**](wfm__frame_8h.md#function-dp_wfm_frame_desc_crc_ok) read, after any emitting stage (a convolutional code) is undone. A caller holding a coded frame's channel symbols decodes first, as for the check. 
* `rx_len` bits in `rx_bits`; at least the layout's `frame_bits`. 
* `name` the field's name. 
* `value` receives the value. 
* `why` on refusal, receives a static sentence naming the fix; may be NULL. 



**Returns:**

0, or -1 with `why` set and `value` untouched: a NULL argument, no field of that name, a field longer than 64 bits (read it with [**dp\_wfm\_frame\_desc\_field\_bits**](wfm__frame_8h.md#function-dp_wfm_frame_desc_field_bits)), or `rx_len` shorter than the frame.



```C++
const uint8_t    sync_bits[3] = { 1, 0, 1 };
const dp_wfm_seq_t  sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_bits,
                          .len = 3 };
const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
dp_wfm_frame_desc_t d;
dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1); // sync|payload|crc
uint8_t          payload[8] = { 1, 0, 1, 0, 0, 1, 0, 1 }, rx[27];
dp_wfm_frame_assemble_data (&d, NULL, payload, rx, sizeof rx);
uint64_t v = 0;
dp_wfm_frame_desc_field (&d, rx, sizeof rx, "payload", &v, NULL);
// v == 0xA5
```
 


        

<hr>



### function dp\_wfm\_frame\_desc\_field\_bits 

_A named field's received bits, for a field of any length._ 
```C++
size_t dp_wfm_frame_desc_field_bits (
    const dp_wfm_frame_desc_t * d,
    const uint8_t * rx_bits,
    size_t rx_len,
    const char * name,
    uint8_t * out,
    size_t max,
    const char ** why
) 
```



As [**dp\_wfm\_frame\_desc\_field**](wfm__frame_8h.md#function-dp_wfm_frame_desc_field), with the bits copied out rather than packed: one per byte, in wire order.




**Parameters:**


* `d` the description `rx_bits` is laid out by. 
* `rx_bits` received bits, one per byte. 
* `rx_len` bits in `rx_bits`; at least the layout's `frame_bits`. 
* `name` the field's name. 
* `out` receives at most `max` bits; NULL with `max` 0 only sizes. 
* `max` capacity of `out`. 
* `why` on refusal, receives a static sentence naming the fix; may be NULL. 



**Returns:**

the field's length in bits (which may exceed `max:` a larger buffer reads it whole), or 0 with `why` set on the refusals [**dp\_wfm\_frame\_desc\_field**](wfm__frame_8h.md#function-dp_wfm_frame_desc_field) names, bar the 64-bit limit.



```C++
const uint8_t    sync_bits[3] = { 1, 0, 1 };
const dp_wfm_seq_t  sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_bits,
                          .len = 3 };
const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
dp_wfm_frame_desc_t d;
dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1); // sync|payload|crc
uint8_t          payload[8] = { 1, 0, 1, 0, 0, 1, 0, 1 }, rx[27];
dp_wfm_frame_assemble_data (&d, NULL, payload, rx, sizeof rx);
uint8_t crc[16];
size_t  n = dp_wfm_frame_desc_field_bits (&d, rx, sizeof rx, "crc",
                                          crc, sizeof crc, NULL);
// n == 16; crc holds the trailer's bits as received
```
 


        

<hr>



### function dp\_wfm\_frame\_desc\_gap 

_The gap a frame opens with, in bits._ 
```C++
size_t dp_wfm_frame_desc_gap (
    const dp_wfm_frame_desc_t * d
) 
```



A first field of literal zeros that no stage covers. A covered field of zeros is no gap, because a randomizer or a code sends something else. The field's name plays no part, so in a description with no stage at all a header that starts with zeros counts as a gap: nothing in such a description tells the two apart.




**Parameters:**


* `d` the description. 



**Returns:**

the gap's length, or 0 without one or if `d` does not lay out.




**See also:** docs/design/async-receiver-frame.md, what a receiver uses it for. 



        

<hr>



### function dp\_wfm\_frame\_desc\_layout 

_Derive every field offset, every stage span and both lengths._ 
```C++
int dp_wfm_frame_desc_layout (
    const dp_wfm_frame_desc_t * d,
    dp_wfm_frame_desc_layout_t * out
) 
```



The one operation both shipped framers already have, widened: this is the common frame's arithmetic and `dp_ccsds_tm_frame_layout()`'s, with the field and stage lists supplied rather than fixed.


A derived field whose producing stage covers no caller-supplied bits is dropped to zero length — which is the general form of the rule the common frame has always applied, that a CRC over an empty payload protects nothing and is not emitted.


An EMITTING stage (`emit_num` set) is refused unless it covers the whole frame and is the last stage that runs. Refusing here is the point: such a description used to lay out perfectly and then be unassemblable for ever, because `out_bits` was computed from the cover while [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble) hands the kernel the whole frame. The caller got a 0 from `assemble` and no way to learn that the geometry, not the data, was wrong. Geometry is decided here, so it is refused here.


A field that declares `bits` but supplies no sequence is DERIVED, and one that names no producing stage (`derived_by` zero) is refused for the same reason. It used to lay out at zero length: the frame came out short, the stage that should have filled the field ran over a cover whose tail no longer existed, and the caller got a record rather than an error. Every reader funnels through here, so refusing at this one point covers the scene JSON and the CLI as well as the builder — which cannot reach the state at all, since [**dp\_wfm\_frame\_add\_stage**](wfm__frame_8h.md#function-dp_wfm_frame_add_stage) wires the producer from the cover it is given.


A frame draws from ONE data source, so it carries at most one DP\_WFM\_SEQ\_DATA field; a second is refused. The data field's length counts like any other, so a frame's geometry is known before its data is.


A COUNT field ([**dp\_wfm\_frame\_set\_count**](wfm__frame_8h.md#function-dp_wfm_frame_set_count)) is refused when it cannot say what it counts: the counted bits are not a whole number of units, or the value is negative or does not fit the field. A frame has at most one, of 1 to 64 bits.




**Parameters:**


* `d` the description. 
* `out` receives the layout. 



**Returns:**

0, or -1 if `d` or `out` is NULL, a count or a cover runs past its array, a derived field names no producing stage, an emitting stage covers less than the whole frame or has a running stage after it, the frame has two data fields, an emitting stage shrinks the frame (its output is shorter than the frame, which assembly cannot place, #3328), a count field cannot hold its count or is not the only one, or a size wraps: a field's bits, a stage's span, the frame's bits or its emitted bits does not fit a size\_t (#3321). A description refused here is never assembled, so no caller sizes a buffer from a wrapped frame. 





        

<hr>



### function dp\_wfm\_frame\_desc\_marker 

_The marker a receiver finds a frame by, and the gap ahead of it._ 
```C++
int dp_wfm_frame_desc_marker (
    const dp_wfm_frame_desc_t * d,
    uint8_t * marker,
    size_t max,
    size_t * len,
    size_t * off,
    size_t * gap,
    const char ** why
) 
```



The marker is the field [**dp\_wfm\_frame\_set\_marker**](wfm__frame_8h.md#function-dp_wfm_frame_set_marker) named, or else the last field of given bits ahead of the first field that a stage covers or whose bits are not known in advance. For the CCSDS 415.1-B-1 period it is the start sequence. With several such fields and no stage behind them, nothing says which it is, and it has to be named. A dotted field is never the marker: an alternating run looks the same two symbols later, and inverted one symbol later, so it gives neither place nor sign.


The gap is [**dp\_wfm\_frame\_desc\_gap()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_gap)'s; it may be absent, and it is never the marker.




**Parameters:**


* `d` the description. 
* `marker` receives the marker's bits, one per byte; NULL only sizes. 
* `max` capacity of `marker`. 
* `len` receives the marker's length in bits. 
* `off` receives the marker's first bit in the frame. 
* `gap` receives the gap's length in bits, 0 without one. 
* `why` on refusal, receives a static sentence naming the fix; may be NULL. 



**Returns:**

0, or -1 with `why` set and `len`, `off` and `gap` unwritten: the description does not lay out, the named field does not qualify, several do and none is named, or none does (a convolutional code covers the whole frame, so with one there is no marker on the wire), a generated field does not generate, or `max` is too small.




**See also:** docs/design/frame-description.md, the model, and docs/design/async-receiver-frame.md, the receiver that uses it. 



        

<hr>



### function dp\_wfm\_frame\_desc\_max\_bits 

_Bits of the longest frame a description can stand for._ 
```C++
size_t dp_wfm_frame_desc_max_bits (
    const dp_wfm_frame_desc_t * d
) 
```



With a count field, the frame whose count is the largest the field holds; without one, the one length it has. A receiver sizes its buffer from this.




**Parameters:**


* `d` the description. 



**Returns:**

the frame's bits before any emitting stage, or 0 if `d` does not lay out or no frame has the largest count. 





        

<hr>



### function dp\_wfm\_frame\_desc\_min\_bits 

_The bits of the shortest frame the description can have._ 
```C++
size_t dp_wfm_frame_desc_min_bits (
    const dp_wfm_frame_desc_t * d
) 
```



The other end of [**dp\_wfm\_frame\_desc\_max\_bits()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_max_bits): with a count field, the layout at the smallest count that leaves the data field a bit or more. Once a receiver holds this many, the count is in, whatever it says.




**Parameters:**


* `d` the description; unchanged. 



**Returns:**

the length in bits, or 0 when `d` does not lay out or no count its field can hold is a frame. 





        

<hr>



### function dp\_wfm\_frame\_desc\_resize 

_Give the data field the length a received count says._ 
```C++
int dp_wfm_frame_desc_resize (
    dp_wfm_frame_desc_t * d,
    uint64_t count,
    const char ** why
) 
```



The receive side of [**dp\_wfm\_frame\_set\_count**](wfm__frame_8h.md#function-dp_wfm_frame_set_count). A receiver reads the count field from a frame's first bits and calls this; the layout of `d` is then that frame's.




**Parameters:**


* `d` the description; its data field's length is changed. 
* `count` the count field's value, as received. 
* `why` on refusal, receives a static sentence; may be NULL. 



**Returns:**

0, or -1 with `why` set and `d` unchanged: no count field, or a count no frame of this description can have (shorter than the fields that are always there, or wider than the field). A receiver takes that as a false marker. 





        

<hr>



### function dp\_wfm\_frame\_desc\_rx 

_What a receiver is told by a frame description: its sync word and its length._ 
```C++
int dp_wfm_frame_desc_rx (
    const dp_wfm_frame_desc_t * d,
    uint8_t * sync,
    size_t sync_max,
    size_t * sync_len,
    size_t * frame_syms,
    const char ** why
) 
```



A receiver that demodulates a frame must know the bits to correlate for (the sync word) and how many symbols the frame occupies. Both are in the description the transmitter spread, so both are read from it here, by the layout the transmitter's assembler uses, rather than restated by each caller from the field lengths it happens to remember.


**The sync word is field 0.** That holds for `dp_wfm_frame_fixed()` without a preamble and for a CCSDS CADU, whose fields have no names. Field 0 is refused when it is empty, derived or a data field (the receiver needs bits it knows), when any stage covers it (a stage that rewrites the sync word on the wire leaves the receiver correlating against bits nobody sent), or when it is named `preamble` (a DSSS preamble is sent unspread and is not a field of the spread frame).


**A description with an emitting stage is refused** (`out_bits` differs from `frame_bits`, as a convolutional code makes it): the code covers the sync word, so frame synchronisation would have to run after the Viterbi.




**Parameters:**


* `d` the description. 
* `sync` receives field 0's bits, one per byte. 
* `sync_max` capacity of `sync`. 
* `sync_len` receives field 0's length in bits. 
* `frame_syms` receives the frame's length in symbols, one per bit, counted from the sync word on and sync included. 
* `why` on refusal, receives a static sentence naming the fix; may be `NULL`. 



**Returns:**

0, or -1 with `why` set. Nothing is written on refusal.



```C++
const uint8_t    bits[3] = { 1, 0, 1 };
const dp_wfm_seq_t  sync    = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits,
                             .len = 3 };
const dp_wfm_seq_t  data    = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
dp_wfm_frame_desc_t d;
dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1); // sync|data:8|crc16
uint8_t      w[3];
size_t       n = 0, frame = 0;
const char  *why = NULL;
if (dp_wfm_frame_desc_rx (&d, w, sizeof w, &n, &frame, &why) != 0
    || n != 3 || frame != 3 + 8 + 16 || w[0] != 1 || w[1] != 0)
  return 1;
```
 


        

<hr>



### function dp\_wfm\_frame\_field\_index 

_Index of the field called_ `name` _, or -1._
```C++
int dp_wfm_frame_field_index (
    const dp_wfm_frame_desc_t * d,
    const char * name
) 
```



The lookup the whole naming idea rests on, and it is deliberately the ONLY one: names resolve to indices here and nowhere else, so every existing index-taking entry point keeps working unchanged and there is one place a rename can be wrong.


An empty or NULL `name` finds nothing rather than matching the first unnamed field — an unnamed field is anonymous, not named `""`, and matching it would make an unnamed description answer questions about fields it does not have.




**Parameters:**


* `d` the description. 
* `name` the field name, NUL-terminated. 



**Returns:**

the field's index, or -1 if `d` or `name` is NULL, `name` is empty, or no field carries it. 





        

<hr>



### function dp\_wfm\_frame\_fixed 

_Describe the common frame:_ `[preamble x reps | sync | payload | crc]` _._
```C++
int dp_wfm_frame_fixed (
    dp_wfm_frame_desc_t * d,
    const dp_wfm_seq_t * preamble,
    size_t reps,
    const dp_wfm_seq_t * sync,
    const dp_wfm_seq_t * payload,
    int crc
) 
```



The one fixed layout every face reaches without writing a description of its own — `wfmgen`'s `--acq-code`, `--sync` and `--crc`, a scene's keys of the same names, the `Frame` object and the receiver harnesses. It is built through the general by-name builder, so what comes back is an ordinary description with fields called `"preamble"`, `"sync"`, `"payload"` and `"crc"`, and there is no second layout behind it.


A field is present when its sequence has a LENGTH, never merely a pointer, and the preamble additionally needs `reps:` a length with no bits reaches [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble) and is refused there, rather than being dropped here and assembling a frame quietly missing it. The payload is always a field, even an empty one, so that a CRC always has something to cover — and a CRC over an empty payload lays out as a stage that did not run, because a trailer over nothing protects nothing.


The sequences are BORROWED, as everywhere in a description: they must outlive `d`.




**Parameters:**


* `d` receives the description; overwritten. 
* `preamble` preamble sequence; NULL or zero-length for none. 
* `reps` preamble repetitions; 0 means no preamble. 
* `sync` sync-word sequence; NULL or zero-length for none. 
* `payload` payload sequence; NULL for an empty payload. 
* `crc` non-zero: a CRC-16-CCITT trailer over the payload. 



**Returns:**

0, or -1 if `d` is NULL.



```C++
// Barker-13 sync over a 16-bit payload, with a CRC-16 trailer.
static const uint8_t b13[13] = {1,1,1,1,1,0,0,1,1,0,1,0,1};
static const uint8_t pay[16] = {0,1,1,0,1,0,0,1,1,1,0,0,0,1,0,1};
dp_wfm_seq_t sync = { .kind = DP_WFM_SEQ_LITERAL, .bits = b13, .len = 13 };
dp_wfm_seq_t data = { .kind = DP_WFM_SEQ_LITERAL, .bits = pay, .len = 16 };
dp_wfm_frame_desc_t d;
dp_wfm_frame_desc_layout_t l;
dp_wfm_frame_fixed (&d, NULL, 0, &sync, &data, 1);
dp_wfm_frame_desc_layout (&d, &l);   // l.frame_bits == 13 + 16 + 16
```
 


        

<hr>



### function dp\_wfm\_frame\_rx\_total 

_One frame's counts, summed over its stages._ 
```C++
dp_wfm_frame_stage_rx_t dp_wfm_frame_rx_total (
    const dp_wfm_frame_rx_t * rx
) 
```



`units`, `ok`, `corrected` and `symbols` are the sums over the stages, and `checked` is how many stages were undone. `leading` is 0: the units of different stages do not follow each other.




**Parameters:**


* `rx` what [**dp\_wfm\_frame\_check**](wfm__frame_8h.md#function-dp_wfm_frame_check) wrote; must be non-NULL. 



**Returns:**

the sums. 





        

<hr>



### function dp\_wfm\_frame\_set\_count 

_Make a field the count of others: a length in the frame itself._ 
```C++
int dp_wfm_frame_set_count (
    dp_wfm_frame_desc_t * d,
    const char * name,
    const char * first,
    const char * last,
    unsigned unit_bits,
    int offset
) 
```



The field was appended with [**dp\_wfm\_frame\_add\_derived**](wfm__frame_8h.md#function-dp_wfm_frame_add_derived), which gives its width; this says what it counts. It is a call of its own because the counted fields usually come after it. Its value is `bits of [first .. last] / unit_bits + offset`, sent most significant bit first, and is worked out at each assembly.




**Parameters:**


* `d` the description. 
* `name` the field that holds the count. 
* `first` name of the first field counted. 
* `last` name of the last field counted; may equal `first`. The run may include `name`. 
* `unit_bits` bits in one unit: 8 counts octets; 0 reads as 1. 
* `offset` added to the units: -1 for a length sent minus one. 



**Returns:**

0, or -1 on NULL, a name no field carries, `last` before `first`, or a `name` that has bits of its own or that a stage fills. Whether the count fits is the layout's to judge ([**dp\_wfm\_frame\_desc\_layout**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout)), once every field is there.




**See also:** docs/design/frame-description.md

```C++
const dp_wfm_seq_t  data = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
dp_wfm_frame_desc_t d    = { 0 };
dp_wfm_frame_add_derived (&d, "length", 8);
dp_wfm_frame_add_field (&d, "data", &data, 1);
if (dp_wfm_frame_set_count (&d, "length", "length", "data", 8, -1) != 0)
  return 1;
uint8_t payload[24] = { 0 }, frame[32];
dp_wfm_frame_assemble_data (&d, NULL, payload, frame, 32);
// four octets, minus one: frame starts 0 0 0 0 0 0 1 1
if (frame[5] != 0 || frame[6] != 1 || frame[7] != 1)
  return 1;
```
 


        

<hr>



### function dp\_wfm\_frame\_set\_fixed 

_Say that a field holds the described bits in every frame._ 
```C++
int dp_wfm_frame_set_fixed (
    dp_wfm_frame_desc_t * d,
    const char * name
) 
```



For a receiver: a start with other bits there is no frame. A version or a spare field is such a field; an identifier or a sequence number is not, although a description gives bits for it as well, because the next frame has others. Nothing is checked unless it is said here.


It changes nothing that is sent.




**Parameters:**


* `d` the description. 
* `name` a field whose bits are given. 



**Returns:**

0, or -1 with `d` unchanged: no field of that name, or one whose bits are not given (data, a count, a field a stage fills). 





        

<hr>



### function dp\_wfm\_frame\_set\_marker 

_Name the field a receiver finds the frame by._ 
```C++
int dp_wfm_frame_set_marker (
    dp_wfm_frame_desc_t * d,
    const char * name
) 
```



[**dp\_wfm\_frame\_desc\_marker()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_marker) works the marker out where a stage tells it: the last given field ahead of what the stages cover. Without a stage a header's given bits look like a marker too, and the caller names the one to look for. Naming a second field moves the mark.




**Parameters:**


* `d` the description. 
* `name` a field whose bits are given: a literal, or a generated sequence that is not the alternating run. 



**Returns:**

0, or -1 with `d` unchanged: no field of that name, or one whose bits are not given (data, a count, a field a stage fills), or an alternating run, which looks the same two bits later. A marker that a stage covers, or that stands behind a field whose bits vary, is refused by [**dp\_wfm\_frame\_desc\_marker()**](wfm__frame_8h.md#function-dp_wfm_frame_desc_marker), once every field and stage is there.



```C++
static const uint8_t word[8] = { 1, 1, 1, 0, 1, 0, 1, 1 };
static const uint8_t id[4]   = { 0, 1, 1, 0 };
const dp_wfm_seq_t w = { .kind = DP_WFM_SEQ_LITERAL, .bits = word,
                         .len = 8 };
const dp_wfm_seq_t i = { .kind = DP_WFM_SEQ_LITERAL, .bits = id,
                         .len = 4 };
const dp_wfm_seq_t p = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
dp_wfm_frame_desc_t d = { 0 };
dp_wfm_frame_add_field (&d, "sync", &w, 1);
dp_wfm_frame_add_field (&d, "id", &i, 1);
dp_wfm_frame_add_field (&d, "data", &p, 1);
size_t n, off, gap;
// no stage says where the marker ends: refused until it is named
if (dp_wfm_frame_desc_marker (&d, NULL, 0, &n, &off, &gap, NULL) == 0)
  return 1;
if (dp_wfm_frame_set_marker (&d, "sync") != 0
    || dp_wfm_frame_desc_marker (&d, NULL, 0, &n, &off, &gap, NULL) != 0
    || n != 8)
  return 1;
```
 


        

<hr>



### function dp\_wfm\_parse\_u64 

_Read an unsigned integer the way a Field's numbers are read._ 
```C++
int dp_wfm_parse_u64 (
    const char * p,
    size_t n,
    uint64_t * v
) 
```



THE number reader of the Field grammar, public so that a caller reading integers from text  wfmgen's numeric flags  applies the same rule rather than a second one (doppler#1611): decimal, or hex after `0x` (`0X`), consumed WHOLE. A sign, a space, a trailing character, an empty token, a bare `0x` and a value past `UINT64_MAX` are refused, and a leading `0` is decimal, never octal.




**Parameters:**


* `p` the text; need not be NUL-terminated. 
* `n` its length in bytes. 
* `v` receives the value; untouched on refusal. 



**Returns:**

0, or -1 for text outside the rule.



```C++
uint64_t v;
int ok  = dp_wfm_parse_u64 ("0x10", 4, &v); // 0, v == 16
int dec = dp_wfm_parse_u64 ("010", 3, &v);  // 0, v == 10, not octal
int bad = dp_wfm_parse_u64 ("4x", 2, &v);   // -1, v unchanged
```
 


        

<hr>



### function dp\_wfm\_seq\_bits 

_Write_ `s's` _bits, whatever produces them. Returns the count._
```C++
size_t dp_wfm_seq_bits (
    const dp_wfm_seq_t * s,
    uint8_t * out,
    size_t max_out
) 
```



The one place a `dp_wfm_seq_t` becomes bits. A descriptor materialises its own fields through this, and a consumer that takes a RAW ARRAY rather than a description  the DSSS chip builder is the one in this tree  calls it to expand a generated sequence into a buffer first. Without that, `bits` is NULL for every generated kind and the array consumer reads through it.




**Parameters:**


* `s` the sequence; a LITERAL copies, the generated kinds run their generator. 
* `out` receives `s->len` bits, one per byte. 
* `max_out` capacity; 0 is returned if `s->len` exceeds it. 



**Returns:**

bits written, or 0 if the sequence is unbuildable (a LITERAL with no array, a length past `max_out`, a generator that refused its own parameters) or has no bits of its own (DP\_WFM\_SEQ\_DATA, whose bits are its data source's). 





        

<hr>



### function dp\_wfm\_seq\_pn\_create 

_The PN generator a_ DP\_WFM\_SEQ\_PN _sequence names, at its first bit. NULL if it names none._
```C++
dp_pn_state_t * dp_wfm_seq_pn_create (
    const dp_wfm_seq_t * s
) 
```



The ONE resolution of a PN sequence's defaults: a zero `poly` is the maximal-length polynomial for its register (and a register that has none is refused), and a zero `seed` is 1. [**dp\_wfm\_seq\_bits**](wfm__frame_8h.md#function-dp_wfm_seq_bits) renders a field through it, and a `pn:0` data source keeps one running across frames, so a stream's chunk `k` is bits `[k LEN, (k+1) LEN)` of the very sequence its Field names.




**Parameters:**


* `s` a sequence of kind DP\_WFM\_SEQ\_PN; any other kind is NULL. 



**Returns:**

a generator the caller frees with `dp_pn_destroy()`, or NULL.



```C++
dp_wfm_seq_t      q = { .kind = DP_WFM_SEQ_PN, .len = 31, .reg_bits = 5 };
dp_pn_state_t *p = dp_wfm_seq_pn_create (&q);
uint8_t        b[31];
dp_pn_generate (p, 31, b, 31);   // one period of the 5-bit m-sequence
dp_pn_destroy (p);
```
 


        

<hr>
## Macro Definition Documentation





### define DP\_WFM\_FIELD\_MAX\_BITS 

_Bits one Field may hold,_ `LEN * REPS` _; the grammar refuses more._
```C++
#define DP_WFM_FIELD_MAX_BITS `261120`
```



Derived, not picked. The longest frame a shipped stage accepts is the CCSDS Reed-Solomon codeblock at its deepest interleaving, 255 symbols x 8 bits x depth 8 = 16320 bits. The margin is 16, the smallest power of two that still admits a Field one whole period of the default CCSDS randomiser long (131071 bits; 8 x 16320 falls 511 short). A Field is a finite run of a frame, so a longer one is a STREAM, which is a data source's job, not a Field's. The bound is checked at parse, before any allocation sized by the caller's number. `ccsds_tm/desc.c` re-derives it from the R-S constants at compile time, so it cannot drift. 


        

<hr>



### define DP\_WFM\_FRAME\_CRC\_BITS 

_Bits of CRC-16-CCITT, when a frame carries one._ 
```C++
#define DP_WFM_FRAME_CRC_BITS `16u`
```




<hr>



### define DP\_WFM\_FRAME\_MAX\_FIELDS 

_Fields one description may carry._ 
```C++
#define DP_WFM_FRAME_MAX_FIELDS `16`
```



Raised from 8 against a measurement rather than a feeling: the deepest description doppler builds today is SIX fields (ASM, preamble, sync, payload, CRC, R-S parity) and FIVE stages, so 8 left room for two more fields — and a user frame that adds a header and a tail to that shape reaches the old ceiling exactly. The descriptor is a POD carried by value, so the cost is bytes on a stack frame: 1136 -&gt; 2152, which is still a comfortable local. 


        

<hr>



### define DP\_WFM\_FRAME\_MAX\_STAGES 

_Stages one description may carry._ 
```C++
#define DP_WFM_FRAME_MAX_STAGES `8`
```




<hr>



### define DP\_WFM\_FRAME\_NAME\_MAX 

_Bytes a field's name may use, NUL included._ 
```C++
#define DP_WFM_FRAME_NAME_MAX `16`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_frame.h`

