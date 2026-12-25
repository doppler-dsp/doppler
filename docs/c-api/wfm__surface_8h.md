

# File wfm\_surface.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_surface.h**](wfm__surface_8h.md)

[Go to the source code of this file](wfm__surface_8h_source.md)

_The wfm field surface table: every source and segment field a non-Python face reads or writes by name._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include "doppler/wfm/wfm_compose.h"`
* `#include "doppler/wfm/wfm_names.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_wfm\_surface\_exclusive\_t**](structdp__wfm__surface__exclusive__t.md) <br> |
| struct | [**dp\_wfm\_surface\_row\_t**](structdp__wfm__surface__row__t.md) <br> |


## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_wfm\_json\_level\_t**](#enum-dp_wfm_json_level_t)  <br> |
| enum  | [**dp\_wfm\_surf\_owner\_t**](#enum-dp_wfm_surf_owner_t)  <br> |
| enum  | [**dp\_wfm\_sv\_kind\_t**](#enum-dp_wfm_sv_kind_t)  <br> |
| enum  | [**wfm\_\_surface\_8h\_1a05589fbab0657f08285ebdfe93f5ec9e**](#enum-wfm__surface_8h_1a05589fbab0657f08285ebdfe93f5ec9e)  <br> |






## Public Static Attributes

| Type | Name |
| ---: | :--- |
|  const char \*const  \*const | [**DP\_WFM\_JSON\_KEYS**](#variable-dp_wfm_json_keys)   = `/* multi line expression */`<br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_FIELD**](#variable-dp_wfm_json_keys_field)   = `/* multi line expression */`<br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_FRAME**](#variable-dp_wfm_json_keys_frame)   = `/* multi line expression */`<br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_INLINE\_SEGMENT**](#variable-dp_wfm_json_keys_inline_segment)  <br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_ROOT**](#variable-dp_wfm_json_keys_root)   = `/* multi line expression */`<br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_SOURCE**](#variable-dp_wfm_json_keys_source)  <br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_STAGE**](#variable-dp_wfm_json_keys_stage)   = `/* multi line expression */`<br> |
|  const char \*const | [**DP\_WFM\_JSON\_KEYS\_SUM\_SEGMENT**](#variable-dp_wfm_json_keys_sum_segment)   = `/* multi line expression */`<br> |
|  const [**dp\_wfm\_surface\_row\_t**](structdp__wfm__surface__row__t.md) | [**DP\_WFM\_SURFACE**](#variable-dp_wfm_surface)  <br> |
|  const [**dp\_wfm\_surface\_exclusive\_t**](structdp__wfm__surface__exclusive__t.md) | [**DP\_WFM\_SURFACE\_EXCLUSIVE**](#variable-dp_wfm_surface_exclusive)   = `/* multi line expression */`<br> |
















## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_wfm\_surface\_row\_is\_set**](#function-dp_wfm_surface_row_is_set) (const [**dp\_wfm\_surface\_row\_t**](structdp__wfm__surface__row__t.md) \* r, const void \* base) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_WFM\_SURFACE\_HELP\_AMPLITUDE**](wfm__surface_8h.md#define-dp_wfm_surface_help_amplitude)  `"  --level DB[:DB] Source power in dBFS (&lt;= 0; 0 is unit power). (default 0.0)\n"`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_BITS**](wfm__surface_8h.md#define-dp_wfm_surface_help_bits)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_CODED**](wfm__surface_8h.md#define-dp_wfm_surface_help_coded)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_DOPPLER**](wfm__surface_8h.md#define-dp_wfm_surface_help_doppler)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_DSSS\_BURST**](wfm__surface_8h.md#define-dp_wfm_surface_help_dsss_burst)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_DSSS\_CONT**](wfm__surface_8h.md#define-dp_wfm_surface_help_dsss_cont)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_NOISE**](wfm__surface_8h.md#define-dp_wfm_surface_help_noise)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_OFDM**](wfm__surface_8h.md#define-dp_wfm_surface_help_ofdm)  <br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_PN**](wfm__surface_8h.md#define-dp_wfm_surface_help_pn)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_PULSE**](wfm__surface_8h.md#define-dp_wfm_surface_help_pulse)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_SIGNAL**](wfm__surface_8h.md#define-dp_wfm_surface_help_signal)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_SYMBOLS**](wfm__surface_8h.md#define-dp_wfm_surface_help_symbols)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_HELP\_TYPE**](wfm__surface_8h.md#define-dp_wfm_surface_help_type)  `/* multi line expression */`<br> |
| define  | [**DP\_WFM\_SURFACE\_N\_EXCLUSIVE**](wfm__surface_8h.md#define-dp_wfm_surface_n_exclusive)  `1`<br> |
| define  | [**DP\_WFM\_SURFACE\_REPS\_WHY\_CLI**](wfm__surface_8h.md#define-dp_wfm_surface_reps_why_cli)  `"only --acq-code repeats (a preamble): drop the \*REPS"`<br> |
| define  | [**DP\_WFM\_SURFACE\_REPS\_WHY\_JSON**](wfm__surface_8h.md#define-dp_wfm_surface_reps_why_json)  `"only \"acq\_code\" repeats (a preamble): drop the \*REPS"`<br> |

## Detailed Description


[**wfm\_surface.h**](wfm__surface_8h.md) — GENERATED by scripts/gen\_wfm\_defaults.py


Do not edit. One row per wfm source or segment field that a face other than Python exposes, generated from `modules/wfm_compose.toml` (the rows that declare `cli`) and the headers it names. Every face that reads a field by name reads it from here, so a field cannot be spelled, typed or bounded two ways (docs/design/wfmgen.md, "One surface table"; doppler#853). 


    
## Public Types Documentation




### enum dp\_wfm\_json\_level\_t 

```C++
enum dp_wfm_json_level_t {
    DP_WFM_JSON_ROOT,
    DP_WFM_JSON_INLINE_SEGMENT,
    DP_WFM_JSON_SUM_SEGMENT,
    DP_WFM_JSON_SOURCE,
    DP_WFM_JSON_FRAME,
    DP_WFM_JSON_FIELD,
    DP_WFM_JSON_STAGE,
    DP_WFM_JSON_N_LEVELS
};
```



The keys each object of a scene takes, generated from the schema's `properties` (docs/schema/wfmgen.schema.json). The reader refuses any other key by name: the schema and the reader are one table (#1153). One level per kind of scene object; it indexes DP\_WFM\_JSON\_KEYS. 


        

<hr>



### enum dp\_wfm\_surf\_owner\_t 

```C++
enum dp_wfm_surf_owner_t {
    DP_WFM_SURF_SOURCE,
    DP_WFM_SURF_SEGMENT
};
```



Which struct a row's offsets are into. 


        

<hr>



### enum dp\_wfm\_sv\_kind\_t 

```C++
enum dp_wfm_sv_kind_t {
    DP_WFM_SV_DOUBLE,
    DP_WFM_SV_INT,
    DP_WFM_SV_SIZE,
    DP_WFM_SV_U32,
    DP_WFM_SV_U64,
    DP_WFM_SV_CHOICE,
    DP_WFM_SV_SYMBOLS,
    DP_WFM_SV_FIELD,
    DP_WFM_SV_BESPOKE
};
```



What kind of value a row holds. 


        

<hr>



### enum wfm\_\_surface\_8h\_1a05589fbab0657f08285ebdfe93f5ec9e 

```C++
enum wfm__surface_8h_1a05589fbab0657f08285ebdfe93f5ec9e {
    DP_WFM_SURFACE_source_type,
    DP_WFM_SURFACE_source_freq,
    DP_WFM_SURFACE_source_snr,
    DP_WFM_SURFACE_source_snr_mode,
    DP_WFM_SURFACE_source_seed,
    DP_WFM_SURFACE_source_sps,
    DP_WFM_SURFACE_source_pn_length,
    DP_WFM_SURFACE_source_pn_poly,
    DP_WFM_SURFACE_source_lfsr,
    DP_WFM_SURFACE_source_level,
    DP_WFM_SURFACE_source_background,
    DP_WFM_SURFACE_source_f_end,
    DP_WFM_SURFACE_source_span,
    DP_WFM_SURFACE_source_doppler,
    DP_WFM_SURFACE_source_doppler_rate,
    DP_WFM_SURFACE_source_carrier_hz,
    DP_WFM_SURFACE_source_doppler_lifetime,
    DP_WFM_SURFACE_source_modulation,
    DP_WFM_SURFACE_source_pulse,
    DP_WFM_SURFACE_source_rrc_beta,
    DP_WFM_SURFACE_source_rrc_span,
    DP_WFM_SURFACE_source_symbols,
    DP_WFM_SURFACE_source_acq_code,
    DP_WFM_SURFACE_source_data_code,
    DP_WFM_SURFACE_source_symbol_rate,
    DP_WFM_SURFACE_source_dsss_code_only,
    DP_WFM_SURFACE_source_frame,
    DP_WFM_SURFACE_source_data_from_file,
    DP_WFM_SURFACE_source_data,
    DP_WFM_SURFACE_source_data_len,
    DP_WFM_SURFACE_source_fill,
    DP_WFM_SURFACE_source_code_only_symbols,
    DP_WFM_SURFACE_source_frame_symbols,
    DP_WFM_SURFACE_source_wlan,
    DP_WFM_SURFACE_source_constellation,
    DP_WFM_SURFACE_source_code_rate,
    DP_WFM_SURFACE_source_scrambler_init,
    DP_WFM_SURFACE_source_window,
    DP_WFM_SURFACE_source_mac,
    DP_WFM_SURFACE_source_gap,
    DP_WFM_SURFACE_source_bandwidth,
    DP_WFM_SURFACE_source_standard,
    DP_WFM_SURFACE_source_cell_id,
    DP_WFM_SURFACE_source_control_symbols,
    DP_WFM_SURFACE_source_mac_header,
    DP_WFM_SURFACE_segment_fs,
    DP_WFM_SURFACE_segment_num_samples,
    DP_WFM_SURFACE_segment_off_samples,
    DP_WFM_SURFACE_segment_repeats,
    DP_WFM_SURFACE_segment_delay_samples,
    DP_WFM_SURFACE_segment_gap_noise,
    DP_WFM_SURFACE_N
};
```




<hr>
## Public Static Attributes Documentation




### variable DP\_WFM\_JSON\_KEYS 

```C++
const char* const* const DP_WFM_JSON_KEYS[DP_WFM_JSON_N_LEVELS];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_FIELD 

```C++
const char* const DP_WFM_JSON_KEYS_FIELD[];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_FRAME 

```C++
const char* const DP_WFM_JSON_KEYS_FRAME[];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_INLINE\_SEGMENT 

```C++
const char* const DP_WFM_JSON_KEYS_INLINE_SEGMENT[];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_ROOT 

```C++
const char* const DP_WFM_JSON_KEYS_ROOT[];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_SOURCE 

```C++
const char* const DP_WFM_JSON_KEYS_SOURCE[];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_STAGE 

```C++
const char* const DP_WFM_JSON_KEYS_STAGE[];
```




<hr>



### variable DP\_WFM\_JSON\_KEYS\_SUM\_SEGMENT 

```C++
const char* const DP_WFM_JSON_KEYS_SUM_SEGMENT[];
```




<hr>



### variable DP\_WFM\_SURFACE 

```C++
const dp_wfm_surface_row_t DP_WFM_SURFACE[DP_WFM_SURFACE_N];
```




<hr>



### variable DP\_WFM\_SURFACE\_EXCLUSIVE 

```C++
const dp_wfm_surface_exclusive_t DP_WFM_SURFACE_EXCLUSIVE[1];
```




<hr>
## Public Static Functions Documentation




### function dp\_wfm\_surface\_row\_is\_set 

```C++
static inline int dp_wfm_surface_row_is_set (
    const dp_wfm_surface_row_t * r,
    const void * base
) 
```




<hr>
## Macro Definition Documentation





### define DP\_WFM\_SURFACE\_HELP\_AMPLITUDE 

```C++
#define DP_WFM_SURFACE_HELP_AMPLITUDE `"  --level DB[:DB] Source power in dBFS (<= 0; 0 is unit power). (default 0.0)\n"`
```



wfmgen help option lines for the AMPLITUDE section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_BITS 

```C++
#define DP_WFM_SURFACE_HELP_BITS `/* multi line expression */`
```



wfmgen help option lines for the BITS section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_CODED 

```C++
#define DP_WFM_SURFACE_HELP_CODED `/* multi line expression */`
```



wfmgen help option lines for the CODED section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_DOPPLER 

```C++
#define DP_WFM_SURFACE_HELP_DOPPLER `/* multi line expression */`
```



wfmgen help option lines for the DOPPLER section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_DSSS\_BURST 

```C++
#define DP_WFM_SURFACE_HELP_DSSS_BURST `/* multi line expression */`
```



wfmgen help option lines for the DSSS\_BURST section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_DSSS\_CONT 

```C++
#define DP_WFM_SURFACE_HELP_DSSS_CONT `/* multi line expression */`
```



wfmgen help option lines for the DSSS\_CONT section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_NOISE 

```C++
#define DP_WFM_SURFACE_HELP_NOISE `/* multi line expression */`
```



wfmgen help option lines for the NOISE section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_OFDM 

```C++
#define DP_WFM_SURFACE_HELP_OFDM 
```



wfmgen help option lines for the OFDM section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_PN 

```C++
#define DP_WFM_SURFACE_HELP_PN `/* multi line expression */`
```



wfmgen help option lines for the PN section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_PULSE 

```C++
#define DP_WFM_SURFACE_HELP_PULSE `/* multi line expression */`
```



wfmgen help option lines for the PULSE section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_SIGNAL 

```C++
#define DP_WFM_SURFACE_HELP_SIGNAL `/* multi line expression */`
```



wfmgen help option lines for the SIGNAL section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_SYMBOLS 

```C++
#define DP_WFM_SURFACE_HELP_SYMBOLS `/* multi line expression */`
```



wfmgen help option lines for the SYMBOLS section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_HELP\_TYPE 

```C++
#define DP_WFM_SURFACE_HELP_TYPE `/* multi line expression */`
```



wfmgen help option lines for the TYPE section of USAGE. 


        

<hr>



### define DP\_WFM\_SURFACE\_N\_EXCLUSIVE 

```C++
#define DP_WFM_SURFACE_N_EXCLUSIVE `1`
```



Pairs in DP\_WFM\_SURFACE\_EXCLUSIVE. With 0, the array holds one zeroed entry that no loop reads. 


        

<hr>



### define DP\_WFM\_SURFACE\_REPS\_WHY\_CLI 

```C++
#define DP_WFM_SURFACE_REPS_WHY_CLI `"only --acq-code repeats (a preamble): drop the *REPS"`
```



The command line's reason. 


        

<hr>



### define DP\_WFM\_SURFACE\_REPS\_WHY\_JSON 

```C++
#define DP_WFM_SURFACE_REPS_WHY_JSON `"only \"acq_code\" repeats (a preamble): drop the *REPS"`
```



A scene's (JSON) reason. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_surface.h`

