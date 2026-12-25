

# Struct dp\_wfm\_frame\_desc\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md)



_A frame as a description: what is on the wire, and what covers it._ [More...](#detailed-description)

* `#include <wfm_frame.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_wfm\_field\_t**](structdp__wfm__field__t.md) | [**field**](#variable-field)  <br> |
|  unsigned | [**n\_fields**](#variable-n_fields)  <br> |
|  unsigned | [**n\_stages**](#variable-n_stages)  <br> |
|  [**dp\_wfm\_stage\_t**](structdp__wfm__stage__t.md) | [**stage**](#variable-stage)  <br> |












































## Detailed Description


Two lists, ordered independently, because order and coverage are independent axes: `field` is ordered by POSITION on the wire and `stage` by APPLICATION. In a CCSDS CADU the marker is inserted third and covered by the stage applied fourth, which a single ordered list cannot say.


A standard's framing is a CONFIGURATION of this, in the same way `dp_CCSDS_TM_CONV` configures `dp_conv_code_t` and `dp_CCSDS_TM_RS` configures `dp_rs_code_t`. The common frame is the first such configuration and is built by [**dp\_wfm\_frame\_fixed**](wfm__frame_8h.md#function-dp_wfm_frame_fixed).




**See also:** docs/design/frame-description.md 



    
## Public Attributes Documentation




### variable field 

```C++
dp_wfm_field_t dp_wfm_frame_desc_t::field[DP_WFM_FRAME_MAX_FIELDS];
```



The fields in wire order; entries `[0, n_fields)` are in use. 


        

<hr>



### variable n\_fields 

```C++
unsigned dp_wfm_frame_desc_t::n_fields;
```



Fields in use, 0 to [**DP\_WFM\_FRAME\_MAX\_FIELDS**](wfm__frame_8h.md#define-dp_wfm_frame_max_fields); written by [**dp\_wfm\_frame\_add\_field**](wfm__frame_8h.md#function-dp_wfm_frame_add_field) and [**dp\_wfm\_frame\_add\_derived**](wfm__frame_8h.md#function-dp_wfm_frame_add_derived). 


        

<hr>



### variable n\_stages 

```C++
unsigned dp_wfm_frame_desc_t::n_stages;
```



Stages in use, 0 to [**DP\_WFM\_FRAME\_MAX\_STAGES**](wfm__frame_8h.md#define-dp_wfm_frame_max_stages); written by [**dp\_wfm\_frame\_add\_stage**](wfm__frame_8h.md#function-dp_wfm_frame_add_stage) and [**dp\_wfm\_frame\_add\_stage\_at**](wfm__frame_8h.md#function-dp_wfm_frame_add_stage_at). 


        

<hr>



### variable stage 

```C++
dp_wfm_stage_t dp_wfm_frame_desc_t::stage[DP_WFM_FRAME_MAX_STAGES];
```



The stages in application order; entries `[0, n_stages)` are in use. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_frame.h`

