

# Struct dp\_bch\_codec\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md)



_One code, and whether its decoder corrects._ [More...](#detailed-description)

* `#include <bch_codec_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_bch\_t**](structdp__bch__t.md) | [**bch**](#variable-bch)  <br> |
|  bool | [**correct**](#variable-correct)  <br> |












































## Detailed Description


Allocate with [**dp\_bch\_codec\_create()**](bch__codec__core_8h.md#function-dp_bch_codec_create). Read-only after that. 


    
## Public Attributes Documentation




### variable bch 

```C++
dp_bch_t dp_bch_codec_state_t::bch;
```



the code and its sizes 
 


        

<hr>



### variable correct 

```C++
bool dp_bch_codec_state_t::correct;
```



correct one error, or only detect 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/bch_codec/bch_codec_core.h`

