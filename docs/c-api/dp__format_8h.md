

# File dp\_format.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_format.h**](dp__format_8h.md)

[Go to the source code of this file](dp__format_8h_source.md)

_Complex sample formats, named by their BLUE/Platinum codes._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`

















## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_sample\_type\_t**](#enum-dp_sample_type_t)  <br>_A sample format. The value IS the BLUE code._  |






















## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_format\_chars**](#function-dp_format_chars) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type, char out) <br>_The two characters BLUE writes for_ `type` _(HCB bytes 52/53)._ |
|  unsigned | [**dp\_format\_components**](#function-dp_format_components) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_Components per sample of_ `type` _— 2 for complex, 1 for scalar._ |
|  double | [**dp\_format\_full\_scale**](#function-dp_format_full_scale) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_Full-scale magnitude of one component of_ `type` _— an I, a Q, or a scalar-mode real sample._ |
|  int | [**dp\_format\_is\_valid**](#function-dp_format_is_valid) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_Non-zero when_ `type` _is a format doppler can send and decode._ |
|  size\_t | [**dp\_format\_size**](#function-dp_format_size) ([**dp\_sample\_type\_t**](dp__format_8h.md#enum-dp_sample_type_t) type) <br>_Bytes occupied by one SAMPLE of_ `type` _, or 0 if the code is not one doppler sends._ |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_FMT**](dp__format_8h.md#define-dp_fmt) (mode, type) `/* multi line expression */`<br>_Pack a BLUE two-character format code into a_ `uint16_t` _._ |

## Detailed Description


One vocabulary for the five interleaved-I/Q encodings doppler moves, used by both containers that carry them: the streaming wire header (`stream/stream.h`) and the BLUE file writer (`wfm_writer`). It lives in neither of those because it belongs to neither — the codes are Midas BLUE 1.1 Table 6's, and a transport that had to be linked in order to name a file's sample format would be the wrong dependency in the wrong direction.


There used to be three enumerations of these five types: the stream's `dp_sample_type_t`, `wfm_writer`'s `stype` in "wavegen order", and `wfm_sink.c`'s `WT_*`, plus a `FMTCH[]` table mapping one of them to BLUE and a `BPS[]` table repeating the sizes. They agreed on nothing and were reconciled by hand at every boundary. Naming a format by the code the file format already defines leaves one vocabulary and nothing to translate.


Everything here is a `static inline` over a switch, so a consumer needs the header and no link edge.



```C++
// The wire code and the file's HCB bytes 52/53 are the same two chars.
char code[2];
dp_format_chars (DP_CF64, code);      // code = { 'C', 'D' }
size_t n = dp_format_size (DP_CF64);  // 16 bytes per complex sample
```
 


    
## Public Types Documentation




### enum dp\_sample\_type\_t 

_A sample format. The value IS the BLUE code._ 
```C++
enum dp_sample_type_t {
    DP_CI8 = DP_FMT ('C', 'B'),
    DP_CI16 = DP_FMT ('C', 'I'),
    DP_CI32 = DP_FMT ('C', 'L'),
    DP_CF32 = DP_FMT ('C', 'F'),
    DP_CF64 = DP_FMT ('C', 'D'),
    DP_SI8 = DP_FMT ('S', 'B'),
    DP_SI16 = DP_FMT ('S', 'I'),
    DP_SI32 = DP_FMT ('S', 'L'),
    DP_SF32 = DP_FMT ('S', 'F'),
    DP_SF64 = DP_FMT ('S', 'D')
};
```



Ten formats: five element types in each of the two modes. The element type is the same in both — only the component COUNT differs, which is the whole of what the mode means.


There is no code for a quad or extended float because BLUE defines none — which is the format agreeing with why doppler retired CF128: its representation differs between x86-64 and aarch64 at identical size, so a frame crossed an architecture boundary and decoded to nonsense. 


        

<hr>
## Public Static Functions Documentation




### function dp\_format\_chars 

_The two characters BLUE writes for_ `type` _(HCB bytes 52/53)._
```C++
static inline void dp_format_chars (
    dp_sample_type_t type,
    char out
) 
```



Unpacks rather than translates — the enum value IS the code — so a wire header and a file header cannot disagree about what they carry.




**Parameters:**


* `type` Sample format. 
* `out` Two characters, mode then element type. Not NUL-terminated. 




        

<hr>



### function dp\_format\_components 

_Components per sample of_ `type` _— 2 for complex, 1 for scalar._
```C++
static inline unsigned dp_format_components (
    dp_sample_type_t type
) 
```



Read off the MODE character rather than switched per format, so a format added to the enum above needs no edit here. A code this build does not know reports 0, which is the same answer `dp_format_size` gives and is distinguishable from both valid counts.




**Parameters:**


* `type` Sample format. 



**Returns:**

2, 1, or 0 for an unknown code. 





        

<hr>



### function dp\_format\_full\_scale 

_Full-scale magnitude of one component of_ `type` _— an I, a Q, or a scalar-mode real sample._
```C++
static inline double dp_format_full_scale (
    dp_sample_type_t type
) 
```



The divisor that puts an integer format on the same footing as a float one, so a number derived from samples (a power, an RMS, a headroom) means the same thing whatever the wire carried. 1.0 for the float formats, which are already full-scale, and 0 for a code this build does not know.


2^(N-1), not 2^(N-1)-1: the code grid a converter has is 2^N equally spaced steps of 1/2^(N-1), so this is the scale that maps the normalised range onto that grid exactly and lets a dyadic value round-trip with no error. An input of exactly +1.0 lands one past the type's maximum by construction and the converters saturate it, which is what the mapping means rather than a failure of it. It is the same constant every cvt converter defaults to, in both directions — this function and f32\_to\_i16/i16\_to\_f32 and their int8/int32 siblings must not disagree, and doppler#1117 is what disagreeing cost.




**Parameters:**


* `type` Sample format. 



**Returns:**

Full-scale value per component, or 0. 





        

<hr>



### function dp\_format\_is\_valid 

_Non-zero when_ `type` _is a format doppler can send and decode._
```C++
static inline int dp_format_is_valid (
    dp_sample_type_t type
) 
```



Derived from dp\_format\_size(): a format with no size is not a format. Ask this rather than range-testing — the codes are two packed characters, so "between the first and the last" means nothing. 


        

<hr>



### function dp\_format\_size 

_Bytes occupied by one SAMPLE of_ `type` _, or 0 if the code is not one doppler sends._
```C++
static inline size_t dp_format_size (
    dp_sample_type_t type
) 
```



A sample is one element: two components in mode `'C'` and one in mode `'S'`. It was "bytes per complex sample" until doppler#1032, when the scalar half of the mode axis was instantiated — the rename is the point, because every caller multiplying a sample count by this number is already correct under both and would not be if this returned bytes per COMPONENT.


This switch is the single table: validity, element size and the wire layout all derive from it, so a format added here needs no second edit and a code that is not here is not a doppler format anywhere.




**Parameters:**


* `type` Sample format. 



**Returns:**

Bytes per sample, or 0. 





        

<hr>
## Macro Definition Documentation





### define DP\_FMT 

_Pack a BLUE two-character format code into a_ `uint16_t` _._
```C++
#define DP_FMT (
    mode,
    type
) `/* multi line expression */`
```



Mode in the low byte, element type in the high byte, so a little-endian hex dump of the wire field reads as the two characters in order.


Mode `'C'` is complex — two components per element — and `'S'` is scalar, one. Both are real formats a capture can be in; `'S'` is what a real-valued waveform is written as, and dropping it was why doppler could READ a scalar BLUE file and not write one (doppler#1032). 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_format.h`

