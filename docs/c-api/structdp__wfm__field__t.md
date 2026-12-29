

# Struct dp\_wfm\_field\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md)



_One field of a frame — a run of bits that appears on the wire._ [More...](#detailed-description)

* `#include <wfm_frame.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**bits**](#variable-bits)  <br> |
|  unsigned | [**count\_fields**](#variable-count_fields)  <br> |
|  unsigned | [**count\_first**](#variable-count_first)  <br> |
|  int | [**count\_offset**](#variable-count_offset)  <br> |
|  unsigned | [**count\_unit**](#variable-count_unit)  <br> |
|  unsigned | [**derived\_by**](#variable-derived_by)  <br> |
|  unsigned | [**fixed**](#variable-fixed)  <br> |
|  unsigned | [**marker**](#variable-marker)  <br> |
|  char | [**name**](#variable-name)  <br> |
|  size\_t | [**reps**](#variable-reps)  <br> |
|  [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md) | [**seq**](#variable-seq)  <br> |












































## Detailed Description


Either the caller supplies the bits (`seq`, any [**dp\_wfm\_seq\_kind\_t**](wfm__frame_8h.md#enum-dp_wfm_seq_kind_t)) or a stage produces them (`derived_by` non-zero: a CRC trailer, a block of Reed-Solomon check symbols). Both are fields, because both are on the wire, and making the second one a field is what removes the need for a stage to expand the field it covers. 


    
## Public Attributes Documentation




### variable bits 

```C++
size_t dp_wfm_field_t::bits;
```



derived only: length in bits, sized by its stage 


        

<hr>



### variable count\_fields 

```C++
unsigned dp_wfm_field_t::count_fields;
```



fields counted; 0 = not a count 
 


        

<hr>



### variable count\_first 

```C++
unsigned dp_wfm_field_t::count_first;
```



A COUNT field says how long a run of other fields is, as a frame's own length field does: `count_fields` fields from index `count_first`, in units of `count_unit` bits (0 reads as 1), plus `count_offset`. `count_fields` 0 means the field is not a count. It has `bits` and no sequence, and is not a stage's output: it is filled before any stage runs, so a CRC may cover it. Set by [**dp\_wfm\_frame\_set\_count**](wfm__frame_8h.md#function-dp_wfm_frame_set_count). 


        

<hr>



### variable count\_offset 

```C++
int dp_wfm_field_t::count_offset;
```



added to the units: -1 for "minus 1" 


        

<hr>



### variable count\_unit 

```C++
unsigned dp_wfm_field_t::count_unit;
```



bits a unit; 0 reads as 1 
 


        

<hr>



### variable derived\_by 

```C++
unsigned dp_wfm_field_t::derived_by;
```



0 when the caller supplies this field; otherwise the index of the producing stage, plus one. The `+1` is so a zero-initialised field is a caller-supplied one rather than silently the output of stage 0. 


        

<hr>



### variable fixed 

```C++
unsigned dp_wfm_field_t::fixed;
```



Non-zero on a field that holds the described bits in every frame; see [**dp\_wfm\_frame\_set\_fixed**](wfm__frame_8h.md#function-dp_wfm_frame_set_fixed). 


        

<hr>



### variable marker 

```C++
unsigned dp_wfm_field_t::marker;
```



Non-zero on the field a receiver finds the frame by, when the caller names it; see [**dp\_wfm\_frame\_set\_marker**](wfm__frame_8h.md#function-dp_wfm_frame_set_marker). 


        

<hr>



### variable name 

```C++
char dp_wfm_field_t::name[DP_WFM_FRAME_NAME_MAX];
```



What this field is called, `""` when the caller did not say.


OPTIONAL, and everything keeps working without it: a field is still addressed by index, and a zero-initialised description is still a valid one. What a name buys is the other direction — a receiver slicing a capture asks for `"payload"` rather than for field 2, and a stage's cover reads as a pair of names rather than a pair of offsets into a list the reader has to hold in their head.


That is not a cosmetic difference. `derived_by`, `first_field` and `n_fields` are all INDICES into this array, which is precisely why a frame's every parameter has to be passed positionally, and why `dp_frame_create()` takes 38 arguments.


A fixed array rather than a pointer, so the description stays a POD that can be copied, compared and stack-allocated — the property the whole representation depends on. 


        

<hr>



### variable reps 

```C++
size_t dp_wfm_field_t::reps;
```



repetitions of `seq`, verbatim; 0 means one 
 


        

<hr>



### variable seq 

```C++
dp_wfm_seq_t dp_wfm_field_t::seq;
```



the bits, when the caller supplies them 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_frame.h`

