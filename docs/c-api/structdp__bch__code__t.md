

# Struct dp\_bch\_code\_t



[**ClassList**](annotated.md) **>** [**dp\_bch\_code\_t**](structdp__bch__code__t.md)



_A single-error-correcting BCH code, and how it is sent._ [More...](#detailed-description)

* `#include <bch_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  unsigned | [**filler**](#variable-filler)  <br> |
|  uint32\_t | [**invert**](#variable-invert)  <br> |
|  unsigned | [**n**](#variable-n)  <br> |
|  uint32\_t | [**poly**](#variable-poly)  <br> |












































## Detailed Description


`invert` is part of the code for the reason it is in `dp_conv_code_t :` a decoder that leaves it out agrees with its own encoder and with nobody else's. 


    
## Public Attributes Documentation




### variable filler 

```C++
unsigned dp_bch_code_t::filler;
```



zeros sent after the parity 
 


        

<hr>



### variable invert 

```C++
uint32_t dp_bch_code_t::invert;
```



bit `i` set: the parity bit of `x^i` is sent inverted 
 


        

<hr>



### variable n 

```C++
unsigned dp_bch_code_t::n;
```



bits in a codeword, without the filler 
 


        

<hr>



### variable poly 

```C++
uint32_t dp_bch_code_t::poly;
```



`g(x)`: bit `i` is `x^i`, top bit included 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/bch/bch_core.h`

