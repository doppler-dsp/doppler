

# Struct dp\_agc\_tlm\_t



[**ClassList**](annotated.md) **>** [**dp\_agc\_tlm\_t**](structdp__agc__tlm__t.md)



_Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM); telemetry is observation, not DSP state that migrates._ 

* `#include <agc_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**ctx**](#variable-ctx)  <br> |
|  int32\_t | [**id\_gain**](#variable-id_gain)  <br> |
|  int32\_t | [**id\_level**](#variable-id_level)  <br> |












































## Public Attributes Documentation




### variable ctx 

```C++
dp_tlm_t* dp_agc_tlm_t::ctx;
```



Borrowed telemetry context; NULL = detached. 


        

<hr>



### variable id\_gain 

```C++
int32_t dp_agc_tlm_t::id_gain;
```



Probe id of "&lt;prefix&gt;.gain\_db", from a successful [**dp\_agc\_set\_telemetry()**](agc__core_8h.md#function-dp_agc_set_telemetry). 
 


        

<hr>



### variable id\_level 

```C++
int32_t dp_agc_tlm_t::id_level;
```



Probe id of "&lt;prefix&gt;.level\_db", from the same attach. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/agc/agc_core.h`

