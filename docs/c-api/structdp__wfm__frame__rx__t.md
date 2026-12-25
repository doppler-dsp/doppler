

# Struct dp\_wfm\_frame\_rx\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_frame\_rx\_t**](structdp__wfm__frame__rx__t.md)



_What_ [_**dp\_wfm\_frame\_check**_](wfm__frame_8h.md#function-dp_wfm_frame_check) _found, stage by stage._[More...](#detailed-description)

* `#include <wfm_frame.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  unsigned | [**checked**](#variable-checked)  <br> |
|  unsigned | [**n\_stages**](#variable-n_stages)  <br> |
|  [**dp\_wfm\_frame\_stage\_rx\_t**](structdp__wfm__frame__stage__rx__t.md) | [**stage**](#variable-stage)  <br> |












































## Detailed Description


Indexed the same as the description's stages, so a caller reads the result beside the declaration that produced it. 


    
## Public Attributes Documentation




### variable checked 

```C++
unsigned dp_wfm_frame_rx_t::checked;
```



stages actually reversed here 
 


        

<hr>



### variable n\_stages 

```C++
unsigned dp_wfm_frame_rx_t::n_stages;
```



Entries of `stage` in use: the description's stage count. 


        

<hr>



### variable stage 

```C++
dp_wfm_frame_stage_rx_t dp_wfm_frame_rx_t::stage[DP_WFM_FRAME_MAX_STAGES];
```



One result per stage, indexed as the description's `stage`. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_frame.h`

