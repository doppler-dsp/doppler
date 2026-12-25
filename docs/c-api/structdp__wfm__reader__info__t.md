

# Struct dp\_wfm\_reader\_info\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_reader\_info\_t**](structdp__wfm__reader__info__t.md)



[More...](#detailed-description)

* `#include <wfm_reader_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**endian**](#variable-endian)  <br> |
|  double | [**fc**](#variable-fc)  <br> |
|  int | [**fc\_source**](#variable-fc_source)  <br> |
|  int | [**file\_type**](#variable-file_type)  <br> |
|  double | [**fs**](#variable-fs)  <br> |
|  int | [**fs\_source**](#variable-fs_source)  <br> |
|  int | [**mode**](#variable-mode)  <br> |
|  size\_t | [**num\_samples**](#variable-num_samples)  <br> |
|  int | [**sample\_type**](#variable-sample_type)  <br> |
|  int | [**t0\_source**](#variable-t0_source)  <br> |
|  double | [**t0\_unix\_sec**](#variable-t0_unix_sec)  <br> |
|  size\_t | [**trailing\_bytes**](#variable-trailing_bytes)  <br> |












































## Detailed Description


Resolved metadata for an open capture. Fields the file type does not carry are 0 (`fs`/`fc` for raw/CSV, `num_samples` for a stream). 


    
## Public Attributes Documentation




### variable endian 

```C++
int dp_wfm_reader_info_t::endian;
```



0 little, 1 big. 


        

<hr>



### variable fc 

```C++
double dp_wfm_reader_info_t::fc;
```



centre frequency (Hz); 0 if unknown. 


        

<hr>



### variable fc\_source 

```C++
int dp_wfm_reader_info_t::fc_source;
```



dp\_wfm\_fc\_source\_t: where `fc` was read from. 


        

<hr>



### variable file\_type 

```C++
int dp_wfm_reader_info_t::file_type;
```



detected dp\_wfm\_filetype\_t. 


        

<hr>



### variable fs 

```C++
double dp_wfm_reader_info_t::fs;
```



sample rate (Hz); 0 if unknown. 


        

<hr>



### variable fs\_source 

```C++
int dp_wfm_reader_info_t::fs_source;
```



dp\_wfm\_fs\_source\_t: where `fs` was read from. 


        

<hr>



### variable mode 

```C++
int dp_wfm_reader_info_t::mode;
```



dp\_wfm\_mode\_t: 0 complex, 1 scalar (BLUE 'S'). 


        

<hr>



### variable num\_samples 

```C++
size_t dp_wfm_reader_info_t::num_samples;
```



total complex samples; 0 if unknown. 


        

<hr>



### variable sample\_type 

```C++
int dp_wfm_reader_info_t::sample_type;
```



The [**dp\_wfm\_reader\_stype\_t**](wfm__reader__core_8h.md#enum-dp_wfm_reader_stype_t) index of the wire type, 0..9: element type plus 5 for a scalar (one-component) capture  0 cf32 .. 4 ci8, 5 f32 .. 9 i8. The same combined index [**dp\_wfm\_reader\_create**](wfm__reader__core_8h.md#function-dp_wfm_reader_create) takes as a hint and [**dp\_wfm\_reader\_get\_sample\_type**](wfm__reader__core_8h.md#function-dp_wfm_reader_get_sample_type) returns; `mode` repeats the component count on its own. 


        

<hr>



### variable t0\_source 

```C++
int dp_wfm_reader_info_t::t0_source;
```



dp\_wfm\_t0\_source\_t: where `t0` was read from. 


        

<hr>



### variable t0\_unix\_sec 

```C++
double dp_wfm_reader_info_t::t0_unix_sec;
```



capture start, UNIX seconds; 0 if unknown. 


        

<hr>



### variable trailing\_bytes 

```C++
size_t dp_wfm_reader_info_t::trailing_bytes;
```



payload bytes past the last whole sample. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm_reader/wfm_reader_core.h`

