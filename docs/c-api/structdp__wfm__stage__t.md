

# Struct dp\_wfm\_stage\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_stage\_t**](structdp__wfm__stage__t.md)



_One transform, and — the whole point — the fields it covers._ [More...](#detailed-description)

* `#include <wfm_frame.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  unsigned | [**depth**](#variable-depth)  <br> |
|  unsigned | [**emit\_den**](#variable-emit_den)  <br> |
|  unsigned | [**emit\_num**](#variable-emit_num)  <br> |
|  unsigned | [**first\_field**](#variable-first_field)  <br> |
|  uint32\_t | [**kind**](#variable-kind)  <br> |
|  unsigned | [**n\_fields**](#variable-n_fields)  <br> |
|  unsigned | [**unit\_bits**](#variable-unit_bits)  <br> |












































## Detailed Description


**`n_fields` is load-bearing, not a refinement.** `ccsds_tm_frame.h` states the failure this prevents: \*"any chain of optional transforms
applied to 'the frame' is right at three stage boundaries and wrong at
the fourth, and wrong in the direction that still encodes, still decodes
against itself, and syncs to nothing."\* A stage that inherited "whatever
ran before me" would be that chain. CCSDS is the case that proves it — the marker is covered by the inner code and by neither the outer code nor the randomiser — and any frame with a sync word has the same shape.


The cover is what the stage OCCUPIES on the wire, so for a code it is the information _and_ the check symbols it derives. What the stage reads is the cover minus the fields it derives, which is why both are one declaration rather than two that can disagree. 


    
## Public Attributes Documentation




### variable depth 

```C++
unsigned dp_wfm_stage_t::depth;
```



RS / INTERLEAVE: interleaving depth 


        

<hr>



### variable emit\_den 

```C++
dp_wfm_stage_t::emit_den;
```



Denominator of an emitting stage's output ratio: the stage emits `n * emit_num / emit_den` bits for an `n`-bit frame. Read only when `emit_num` is non-zero. 


        

<hr>



### variable emit\_num 

```C++
unsigned dp_wfm_stage_t::emit_num;
```



A stage that consumes the assembled frame and emits a DIFFERENT stream sets these: the output is `n * emit_num / emit_den` bits. `emit_num == 0` means the stage stays inside the frame. Only the inner code does the former today, and it is exactly why [**dp\_wfm\_frame\_desc\_layout\_t**](structdp__wfm__frame__desc__layout__t.md) reports `frame_bits` and `out_bits` as two numbers rather than one.


An emitting stage **covers the WHOLE frame and comes last: no stage that runs may follow it, a second emitting one included**. Both are properties of [**dp\_wfm\_frame\_assemble**](wfm__frame_8h.md#function-dp_wfm_frame_assemble) rather than rules invented for their own sake: it hands `emit` the whole assembled frame and requires exactly `out_bits` back, so a cover narrower than the frame describes something no kernel is ever asked to do, and once the stream is written the frame is gone, so a later stage has nothing to work on. [**dp\_wfm\_frame\_desc\_layout**](wfm__frame_8h.md#function-dp_wfm_frame_desc_layout) refuses both — see there for why that is the right place to say so. A stage that rewrites part of the frame in place is what a partial cover is FOR; that stage sets `emit_num = 0` and an `in_unit` kernel. 


        

<hr>



### variable first\_field 

```C++
unsigned dp_wfm_stage_t::first_field;
```



first field covered 
 


        

<hr>



### variable kind 

```C++
uint32_t dp_wfm_stage_t::kind;
```



The stage's kind: a [**dp\_wfm\_stage\_kind\_t**](wfm__frame_8h.md#enum-dp_wfm_stage_kind_t) value, or a caller's own from DP\_WFM\_STAGE\_USER up. Open on purpose — see the enum. 


        

<hr>



### variable n\_fields 

```C++
unsigned dp_wfm_stage_t::n_fields;
```



fields covered; 0 = does not run 
 


        

<hr>



### variable unit\_bits 

```C++
unsigned dp_wfm_stage_t::unit_bits;
```



INTERLEAVE: bits per interleaved unit; 0 reads as 1. Not folded into `depth`, because the two are independent — depth 8 over octets and depth 8 over bits are different permutations of the same span, and only one of them protects an octet-oriented outer code. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_frame.h`

