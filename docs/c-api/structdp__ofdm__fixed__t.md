

# Struct dp\_ofdm\_fixed\_t



[**ClassList**](annotated.md) **>** [**dp\_ofdm\_fixed\_t**](structdp__ofdm__fixed__t.md)



_One entry of a class's fixed pattern._ 

* `#include <ofdm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int32\_t | [**k**](#variable-k)  <br> |
|  uint32\_t | [**phase**](#variable-phase)  <br> |
|  float \_Complex | [**value**](#variable-value)  <br> |












































## Public Attributes Documentation




### variable k 

```C++
int32_t dp_ofdm_fixed_t::k;
```



Subcarrier, as [**dp\_ofdm\_add\_fixed()**](ofdm__core_8h.md#function-dp_ofdm_add_fixed) takes it. 


        

<hr>



### variable phase 

```C++
uint32_t dp_ofdm_fixed_t::phase;
```



Pattern phase, or DP\_OFDM\_ALL\_PHASES. 
 


        

<hr>



### variable value 

```C++
float _Complex dp_ofdm_fixed_t::value;
```



A pilot, a training value, a boosted pilot. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ofdm/ofdm_core.h`

