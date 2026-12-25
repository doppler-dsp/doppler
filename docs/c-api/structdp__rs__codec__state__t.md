

# Struct dp\_rs\_codec\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_rs\_codec\_state\_t**](structdp__rs__codec__state__t.md)



_A code and the tables derived from it._ [More...](#detailed-description)

* `#include <rs_codec_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_rs\_t**](structdp__rs__t.md) | [**rs**](#variable-rs)  <br> |












































## Detailed Description


One `dp_rs_t` and nothing else. The derived sizes — `n`, `k`, `e` — are read back through the accessors below rather than mirrored into fields here, because two copies of a derived number is how they come to disagree.


Allocate with [**dp\_rs\_codec\_create()**](rs__codec__core_8h.md#function-dp_rs_codec_create). 


    
## Public Attributes Documentation




### variable rs 

```C++
dp_rs_t dp_rs_codec_state_t::rs;
```



The code parameters and GF/generator tables, built and validated by [**dp\_rs\_codec\_create()**](rs__codec__core_8h.md#function-dp_rs_codec_create); read-only after. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/rs_codec/rs_codec_core.h`

