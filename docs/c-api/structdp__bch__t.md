

# Struct dp\_bch\_t



[**ClassList**](annotated.md) **>** [**dp\_bch\_t**](structdp__bch__t.md)



_A code and the sizes that follow from it._ [More...](#detailed-description)

* `#include <bch_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_bch\_code\_t**](structdp__bch__code__t.md) | [**code**](#variable-code)  <br> |
|  unsigned | [**k**](#variable-k)  <br> |
|  size\_t | [**len**](#variable-len)  <br> |
|  unsigned | [**parity**](#variable-parity)  <br> |












































## Detailed Description


Transparent, allocation-free and read-only once [**dp\_bch\_init**](bch__core_8h.md#function-dp_bch_init) has filled it: there is no running state. 


    
## Public Attributes Documentation




### variable code 

```C++
dp_bch_code_t dp_bch_t::code;
```



as given to [**dp\_bch\_init**](bch__core_8h.md#function-dp_bch_init) 
 


        

<hr>



### variable k 

```C++
unsigned dp_bch_t::k;
```



information bits, `n - parity` 
 


        

<hr>



### variable len 

```C++
size_t dp_bch_t::len;
```



bits sent for a codeword, `n + filler` 
 


        

<hr>



### variable parity 

```C++
unsigned dp_bch_t::parity;
```



parity bits: the degree of `g(x)` 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/bch/bch_core.h`

