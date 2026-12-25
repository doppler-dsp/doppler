

# File wfm\_names.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_names.h**](wfm__names_8h.md)

[Go to the source code of this file](wfm__names_8h_source.md)

_The one C home for the waveform enum name tables._ [More...](#detailed-description)
























## Public Static Attributes

| Type | Name |
| ---: | :--- |
|  const char \*const | [**DP\_BITMOD\_NAMES**](#variable-dp_bitmod_names)   = `{ "none", "bpsk", "qpsk" }`<br> |
|  const char \*const | [**DP\_CRC\_NAMES**](#variable-dp_crc_names)   = `{ "none", "crc16" }`<br> |
|  const char \*const | [**DP\_DOPPLER\_LIFETIME\_NAMES**](#variable-dp_doppler_lifetime_names)   = `{ "per\_instance", "persist" }`<br> |
|  const char \*const | [**DP\_ENDIAN\_NAMES**](#variable-dp_endian_names)   = `{ "le", "be" }`<br> |
|  const char \*const | [**DP\_FTYPE\_NAMES**](#variable-dp_ftype_names)   = `{ "raw", "csv", "blue", "sigmf" }`<br> |
|  const char \*const | [**DP\_GAP\_NOISE\_NAMES**](#variable-dp_gap_noise_names)   = `{ "auto", "off" }`<br> |
|  const char \*const | [**DP\_LFSR\_NAMES**](#variable-dp_lfsr_names)   = `{ "galois", "fibonacci" }`<br> |
|  const char \*const | [**DP\_MODE\_NAMES**](#variable-dp_mode_names)   = `{ "auto", "fs", "ebno", "esno" }`<br> |
|  const char \*const | [**DP\_OFDM\_CODE\_RATE\_NAMES**](#variable-dp_ofdm_code_rate_names)   = `{ "1/2", "2/3", "3/4", "5/6", "auto" }`<br> |
|  const char \*const | [**DP\_OFDM\_CONSTELLATION\_NAMES**](#variable-dp_ofdm_constellation_names)   = `{ "bpsk", "qpsk", "qam16", "qam64", "auto", "qam256" }`<br> |
|  const char \*const | [**DP\_OFDM\_MAC\_NAMES**](#variable-dp_ofdm_mac_names)   = `{ "none", "fcs", "data", "auto" }`<br> |
|  const char \*const | [**DP\_OFDM\_STANDARD\_NAMES**](#variable-dp_ofdm_standard_names)   = `{ "auto", "lte", "nr" }`<br> |
|  const char \*const | [**DP\_PULSE\_NAMES**](#variable-dp_pulse_names)   = `{ "rect", "rrc" }`<br> |
|  const char \*const | [**DP\_SEED\_ADVANCE\_NAMES**](#variable-dp_seed_advance_names)   = `{ "none", "noise", "all" }`<br> |
|  const char \*const | [**DP\_SEQ\_KIND\_NAMES**](#variable-dp_seq_kind_names)   = `{ "literal", "pn", "gold", "dotted", "data" }`<br> |
|  const char \*const | [**DP\_STAGE\_KIND\_NAMES**](#variable-dp_stage_kind_names)   = `{ "crc16", "rs", "randomise", "conv", "interleave" }`<br> |
|  const char \*const | [**DP\_STYPE\_NAMES**](#variable-dp_stype_names)   = `/* multi line expression */`<br> |
|  const char \*const | [**DP\_TYPE\_NAMES**](#variable-dp_type_names)   = `/* multi line expression */`<br> |









































## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_N\_OFDM\_CONSTELLATIONS**](wfm__names_8h.md#define-dp_n_ofdm_constellations)  `6`<br> |
| define  | [**DP\_N\_OFDM\_STANDARDS**](wfm__names_8h.md#define-dp_n_ofdm_standards)  `3`<br> |
| define  | [**DP\_N\_STAGE\_KINDS**](wfm__names_8h.md#define-dp_n_stage_kinds)  `5`<br> |
| define  | [**DP\_N\_STYPES**](wfm__names_8h.md#define-dp_n_stypes)  `10`<br> |
| define  | [**DP\_N\_TYPES**](wfm__names_8h.md#define-dp_n_types)  `10`<br> |
| define  | [**DP\_OFDM\_CONSTELLATION\_AUTO**](wfm__names_8h.md#define-dp_ofdm_constellation_auto)  `4`<br> |

## Detailed Description


One definition per enum: the `[[enum]]` manifest order IS the C int, append-only. Each table carries an `SSOT:` annotation naming the `[[enum]]` in just-makeit.toml that owns its contents, the `DP_N_*` macro that sizes it, and the C enum that pins its indices where one exists. `make lint-wfm-enum-tables` reads those annotations and holds all four to each other, so the single-source-of-truth claim is a gate rather than a comment. A table added here without an annotation FAILS that gate.


These existed as per-file copies until the wfm\_writer one silently fell behind (8 entries, no "dsss"; a `< 7` label guard that also dropped "symbols"), and wfmgen.c and wfm\_json.c kept twelve and seven more (doppler#760) — one of which, the `--data` source list, had already drifted into the reverse order. That is the rot this header ends: list order IS the enum value, so a copy that drifts maps a flag to the wrong waveform rather than failing. 


    
## Public Static Attributes Documentation




### variable DP\_BITMOD\_NAMES 

```C++
const char* const DP_BITMOD_NAMES[];
```




<hr>



### variable DP\_CRC\_NAMES 

```C++
const char* const DP_CRC_NAMES[];
```




<hr>



### variable DP\_DOPPLER\_LIFETIME\_NAMES 

```C++
const char* const DP_DOPPLER_LIFETIME_NAMES[];
```




<hr>



### variable DP\_ENDIAN\_NAMES 

```C++
const char* const DP_ENDIAN_NAMES[];
```




<hr>



### variable DP\_FTYPE\_NAMES 

```C++
const char* const DP_FTYPE_NAMES[];
```




<hr>



### variable DP\_GAP\_NOISE\_NAMES 

```C++
const char* const DP_GAP_NOISE_NAMES[];
```




<hr>



### variable DP\_LFSR\_NAMES 

```C++
const char* const DP_LFSR_NAMES[];
```




<hr>



### variable DP\_MODE\_NAMES 

```C++
const char* const DP_MODE_NAMES[];
```




<hr>



### variable DP\_OFDM\_CODE\_RATE\_NAMES 

```C++
const char* const DP_OFDM_CODE_RATE_NAMES[];
```




<hr>



### variable DP\_OFDM\_CONSTELLATION\_NAMES 

```C++
const char* const DP_OFDM_CONSTELLATION_NAMES[];
```




<hr>



### variable DP\_OFDM\_MAC\_NAMES 

```C++
const char* const DP_OFDM_MAC_NAMES[];
```




<hr>



### variable DP\_OFDM\_STANDARD\_NAMES 

```C++
const char* const DP_OFDM_STANDARD_NAMES[];
```




<hr>



### variable DP\_PULSE\_NAMES 

```C++
const char* const DP_PULSE_NAMES[];
```




<hr>



### variable DP\_SEED\_ADVANCE\_NAMES 

```C++
const char* const DP_SEED_ADVANCE_NAMES[];
```




<hr>



### variable DP\_SEQ\_KIND\_NAMES 

```C++
const char* const DP_SEQ_KIND_NAMES[];
```




<hr>



### variable DP\_STAGE\_KIND\_NAMES 

```C++
const char* const DP_STAGE_KIND_NAMES[];
```




<hr>



### variable DP\_STYPE\_NAMES 

```C++
const char* const DP_STYPE_NAMES[];
```




<hr>



### variable DP\_TYPE\_NAMES 

```C++
const char* const DP_TYPE_NAMES[];
```




<hr>
## Macro Definition Documentation





### define DP\_N\_OFDM\_CONSTELLATIONS 

```C++
#define DP_N_OFDM_CONSTELLATIONS `6`
```



Entries in DP\_OFDM\_CONSTELLATION\_NAMES. 


        

<hr>



### define DP\_N\_OFDM\_STANDARDS 

```C++
#define DP_N_OFDM_STANDARDS `3`
```



Entries in DP\_OFDM\_STANDARD\_NAMES. 


        

<hr>



### define DP\_N\_STAGE\_KINDS 

```C++
#define DP_N_STAGE_KINDS `5`
```



Entries in DP\_STAGE\_KIND\_NAMES. 


        

<hr>



### define DP\_N\_STYPES 

```C++
#define DP_N_STYPES `10`
```



Entries in DP\_STYPE\_NAMES. 


        

<hr>



### define DP\_N\_TYPES 

```C++
#define DP_N_TYPES `10`
```



Entries in DP\_TYPE\_NAMES. 


        

<hr>



### define DP\_OFDM\_CONSTELLATION\_AUTO 

```C++
#define DP_OFDM_CONSTELLATION_AUTO `4`
```



DP\_OFDM\_CONSTELLATION\_NAMES' "auto", which no record holds. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_names.h`

