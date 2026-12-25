

# Struct dp\_viterbi\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_viterbi\_state\_t**](structdp__viterbi__state__t.md)



_A streaming maximum-likelihood (Viterbi) decoder._ [More...](#detailed-description)

* `#include <viterbi_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_conv\_code\_t**](structdp__conv__code__t.md) | [**code**](#variable-code)  <br> |
|  uint8\_t \* | [**dec**](#variable-dec)  <br> |
|  size\_t | [**depth**](#variable-depth)  <br> |
|  size\_t | [**fill**](#variable-fill)  <br> |
|  size\_t | [**head**](#variable-head)  <br> |
|  unsigned \* | [**inbit**](#variable-inbit)  <br> |
|  uint32\_t | [**nstate**](#variable-nstate)  <br> |
|  unsigned \* | [**out0**](#variable-out0)  <br> |
|  unsigned \* | [**out1**](#variable-out1)  <br> |
|  unsigned | [**phase**](#variable-phase)  <br> |
|  float \* | [**pm**](#variable-pm)  <br> |
|  float \* | [**pm2**](#variable-pm2)  <br> |
|  uint32\_t \* | [**pred0**](#variable-pred0)  <br> |
|  uint32\_t \* | [**pred1**](#variable-pred1)  <br> |












































## Detailed Description


Opaque and heap-allocated: the path metrics and the traceback ring are sized from the code and the depth, and both are wanted contiguous.


Allocate with [**dp\_viterbi\_create()**](viterbi__core_8h.md#function-dp_viterbi_create). 


    
## Public Attributes Documentation




### variable code 

```C++
dp_conv_code_t dp_viterbi_state_t::code;
```



The code decoded; a copy taken at create. 
 


        

<hr>



### variable dec 

```C++
uint8_t* dp_viterbi_state_t::dec;
```



depth x nstate decisions: which predecessor won 
 


        

<hr>



### variable depth 

```C++
size_t dp_viterbi_state_t::depth;
```



Traceback depth, in information bits. 
 


        

<hr>



### variable fill 

```C++
size_t dp_viterbi_state_t::fill;
```



steps recorded, saturating at depth 
 


        

<hr>



### variable head 

```C++
size_t dp_viterbi_state_t::head;
```



ring cursor, in steps 
 


        

<hr>



### variable inbit 

```C++
unsigned* dp_viterbi_state_t::inbit;
```



per state: the input bit that enters it 
 


        

<hr>



### variable nstate 

```C++
uint32_t dp_viterbi_state_t::nstate;
```



Trellis states, `2^(k-1)`. 
 


        

<hr>



### variable out0 

```C++
unsigned* dp_viterbi_state_t::out0;
```



per state: output word on the pred0 branch 
 


        

<hr>



### variable out1 

```C++
unsigned* dp_viterbi_state_t::out1;
```



per state: output word on the pred1 branch 
 


        

<hr>



### variable phase 

```C++
unsigned dp_viterbi_state_t::phase;
```



position in the puncturing pattern; 0 unpunctured 


        

<hr>



### variable pm 

```C++
float* dp_viterbi_state_t::pm;
```



path metric per state 
 


        

<hr>



### variable pm2 

```C++
float* dp_viterbi_state_t::pm2;
```



the next step's, swapped rather than copied 
 


        

<hr>



### variable pred0 

```C++
uint32_t* dp_viterbi_state_t::pred0;
```



per state: predecessor `(ns << 1) & mask` 
 


        

<hr>



### variable pred1 

```C++
uint32_t* dp_viterbi_state_t::pred1;
```



per state: predecessor `pred0 | 1` 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/viterbi/viterbi_core.h`

