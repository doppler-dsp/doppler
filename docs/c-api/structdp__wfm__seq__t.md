

# Struct dp\_wfm\_seq\_t



[**ClassList**](annotated.md) **>** [**dp\_wfm\_seq\_t**](structdp__wfm__seq__t.md)



_A run of bits, however it is produced._ [More...](#detailed-description)

* `#include <wfm_frame.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  const uint8\_t \* | [**bits**](#variable-bits)  <br> |
|  [**dp\_wfm\_seq\_kind\_t**](wfm__frame_8h.md#enum-dp_wfm_seq_kind_t) | [**kind**](#variable-kind)  <br> |
|  size\_t | [**len**](#variable-len)  <br> |
|  int | [**lfsr**](#variable-lfsr)  <br> |
|  uint64\_t | [**poly**](#variable-poly)  <br> |
|  uint32\_t | [**reg\_bits**](#variable-reg_bits)  <br> |
|  uint64\_t | [**seed**](#variable-seed)  <br> |
|  uint64\_t | [**seed\_a**](#variable-seed_a)  <br> |
|  uint64\_t | [**seed\_b**](#variable-seed_b)  <br> |
|  uint64\_t | [**taps\_a**](#variable-taps_a)  <br> |
|  uint64\_t | [**taps\_b**](#variable-taps_b)  <br> |












































## Detailed Description


`len` is always the OUTPUT length in bits. For the generated kinds it is independent of the register width — `dp_pn_create()`'s `length` argument is the register width (period `2^n - 1`), while `dp_pn_generate(state, n, …)` decides how many bits come out. Conflating the two is easy and costly, so they are named apart here: `reg_bits` against `len`. 


    
## Public Attributes Documentation




### variable bits 

```C++
const uint8_t* dp_wfm_seq_t::bits;
```



LITERAL only; NULL otherwise 
 


        

<hr>



### variable kind 

```C++
dp_wfm_seq_kind_t dp_wfm_seq_t::kind;
```



Which generator produces the bits ([**dp\_wfm\_seq\_kind\_t**](wfm__frame_8h.md#enum-dp_wfm_seq_kind_t)); decides which of the members below are read. 


        

<hr>



### variable len 

```C++
size_t dp_wfm_seq_t::len;
```



output bits; 0 means the field is absent 
 


        

<hr>



### variable lfsr 

```C++
int dp_wfm_seq_t::lfsr;
```



DP\_PN\_GALOIS (0) or DP\_PN\_FIBONACCI (1) 
 


        

<hr>



### variable poly 

```C++
uint64_t dp_wfm_seq_t::poly;
```



0 selects `dp_pn_mls_poly(reg_bits)` — the same "default" `wfm_synth`'s `--pn-poly` means. A literal 0 reaching [**dp\_pn\_create()**](pn__core_8h.md#function-dp_pn_create) is a register with no feedback: it emits the seed and then zeros, which is a CONSTANT field that still looks like a field. 
 


        

<hr>



### variable reg\_bits 

```C++
uint32_t dp_wfm_seq_t::reg_bits;
```



register width 1..64; period 2^reg\_bits - 1 
 


        

<hr>



### variable seed 

```C++
uint64_t dp_wfm_seq_t::seed;
```



0 selects 1; an all-zero register is a fixed point 


        

<hr>



### variable seed\_a 

```C++
dp_wfm_seq_t::seed_a;
```



GOLD only: register A's seed; 0 selects 1, since an all-zero register is a fixed point. 


        

<hr>



### variable seed\_b 

```C++
dp_wfm_seq_t::seed_b;
```



GOLD only: register B's seed; 0 selects 1, as for `seed_a`. 


        

<hr>



### variable taps\_a 

```C++
uint64_t dp_wfm_seq_t::taps_a;
```



GOLD only: feedback taps of register A, a `reg_bits` wide mask. 


        

<hr>



### variable taps\_b 

```C++
dp_wfm_seq_t::taps_b;
```



GOLD only: feedback taps of register B, a `reg_bits` wide mask. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/wfm/wfm_frame.h`

