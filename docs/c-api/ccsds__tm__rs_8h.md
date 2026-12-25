

# File ccsds\_tm\_rs.h



[**FileList**](files.md) **>** [**ccsds\_tm**](dir_755172a25247ef56b5f4144aad408377.md) **>** [**ccsds\_tm\_rs.h**](ccsds__tm__rs_8h.md)

[Go to the source code of this file](ccsds__tm__rs_8h_source.md)

_CCSDS Reed-Solomon (255,223) — the outer code as a CONFIGURATION, and the conventions that only a published value catches._ [More...](#detailed-description)

* `#include "doppler/rs/rs_core.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ccsds\_tm\_rs\_block\_rx\_t**](structdp__ccsds__tm__rs__block__rx__t.md) <br>_What_ [_**dp\_ccsds\_tm\_rs\_decode\_block**_](ccsds__tm__rs_8h.md#function-dp_ccsds_tm_rs_decode_block) _found in one codeblock._ |






## Public Attributes

| Type | Name |
| ---: | :--- |
|  const [**dp\_rs\_code\_t**](structdp__rs__code__t.md) | [**dp\_CCSDS\_TM\_RS**](#variable-dp_ccsds_tm_rs)  <br>_The five numbers 131.0-B-3 section 4.3 picks._  |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_ccsds\_tm\_rs\_codeword\_ok**](#function-dp_ccsds_tm_rs_codeword_ok) (const uint8\_t \* codeword) <br>_Is this a valid codeword? — all 32 syndromes zero._  |
|  uint8\_t | [**dp\_ccsds\_tm\_rs\_conv\_to\_dual**](#function-dp_ccsds_tm_rs_conv_to_dual) (uint8\_t u) <br>_Convert one symbol from the conventional basis to the dual basis._  |
|  int | [**dp\_ccsds\_tm\_rs\_decode**](#function-dp_ccsds_tm_rs_decode) (uint8\_t \* codeword) <br>_Correct up to_ `E = 16` _symbol errors in one codeword, in place._ |
|  size\_t | [**dp\_ccsds\_tm\_rs\_decode\_block**](#function-dp_ccsds_tm_rs_decode_block) (uint8\_t \* block, unsigned depth, [**dp\_ccsds\_tm\_rs\_block\_rx\_t**](structdp__ccsds__tm__rs__block__rx__t.md) \* rx) <br>_Decode an interleaved codeblock in place (4.3.5, 4.4.1)._  |
|  uint8\_t | [**dp\_ccsds\_tm\_rs\_dual\_to\_conv**](#function-dp_ccsds_tm_rs_dual_to_conv) (uint8\_t z) <br>_Convert one symbol from the dual basis back to conventional._  |
|  void | [**dp\_ccsds\_tm\_rs\_encode**](#function-dp_ccsds_tm_rs_encode) (const uint8\_t \* info, uint8\_t \* parity) <br>_Encode one codeword: 223 information symbols in, 32 parity out._  |
|  size\_t | [**dp\_ccsds\_tm\_rs\_encode\_block**](#function-dp_ccsds_tm_rs_encode_block) (const uint8\_t \* info, unsigned depth, uint8\_t \* out) <br>_Encode an interleaved codeblock (4.3.5, 4.4.1)._  |
|  const uint8\_t \* | [**dp\_ccsds\_tm\_rs\_generator**](#function-dp_ccsds_tm_rs_generator) (void) <br>_The 33 coefficients of_ `g(x)` _, in conventional representation._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CCSDS\_TM\_RS\_2E**](ccsds__tm__rs_8h.md#define-dp_ccsds_tm_rs_2e)  `32`<br>_Parity symbols per codeword,_ `2E` _(4.3.2c)._ |
| define  | [**DP\_CCSDS\_TM\_RS\_E**](ccsds__tm__rs_8h.md#define-dp_ccsds_tm_rs_e)  `16`<br>_Correctable symbols per codeword (4.3.2d)._  |
| define  | [**DP\_CCSDS\_TM\_RS\_K**](ccsds__tm__rs_8h.md#define-dp_ccsds_tm_rs_k)  `223`<br>_Information symbols per codeword when_ `E = 16` _(4.3.2d)._ |
| define  | [**DP\_CCSDS\_TM\_RS\_MAX\_DEPTH**](ccsds__tm__rs_8h.md#define-dp_ccsds_tm_rs_max_depth)  `8`<br>_Largest interleaving depth 4.3.5.1 allows._  |
| define  | [**DP\_CCSDS\_TM\_RS\_N**](ccsds__tm__rs_8h.md#define-dp_ccsds_tm_rs_n)  `255`<br>_Symbols per codeword,_ `n = 2^J - 1` _(4.3.2b)._ |

## Detailed Description


CCSDS 131.0-B-3 section 4.3. `J = 8` bits per symbol, `E = 16` correctable symbols, so `n = 255`, `2E = 32` parity symbols and `k = 223`. Systematic.


**The algebra is not here.** `rs/rs_core.h` owns the field, the encoder, the syndromes and the Berlekamp-Massey / Chien / Forney decoder, for any Reed-Solomon code; this file holds [**dp\_CCSDS\_TM\_RS**](ccsds__tm__rs_8h.md#variable-dp_ccsds_tm_rs) — the five numbers 131.0-B-3 picked — plus the two things the standard adds that are _not_ properties of the code: the **dual basis** symbols travel in (4.3.9) and the **interleaver** (4.4.1). A standard choosing a code is a different fact from the code existing, and keeping them apart is what stops the conventions below from being written down twice.


Three things here are NOT the textbook Reed-Solomon a reader will expect, and each is invisible to an encode/decode round trip because a matched decoder inverts whatever the encoder did:



* **The field is not the usual one.** `F(x) = x^8 + x^7 + x^2 + x + 1` (4.3.3), where most implementations reach for `x^8 + x^4 + x^3 + x^2 + 1` out of habit.
* **The generator's roots are powers of `a^11`, not of `a`** — `g(x) = prod (x - a^(11j))` for `j = 128-E .. 127+E` (4.3.4). The standard notes `a^11` is itself primitive, which is what makes this a legitimate but unusual choice. Consecutive powers of `a` give a perfectly good (255,223) code that no CCSDS receiver can decode.
* **Symbols travel in the DUAL (Berlekamp) basis** — 4.3.9.1 says it _shall_ be used. A conventional-basis codeword is self-consistent and matches no spacecraft.




The oracle for the first two is Annex G, which prints every coefficient of `g(x)`; for the third it is **the two matrices 4.3.9.3 prints**, both transcribed into `test_ccsds_tm_rs.c` and checked row by row and across all 256 values.


That check is what settles the basis, and it is worth saying why the obvious one does not. Requiring the two transforms to invert each other is a CONSISTENCY test: any invertible matrix and its inverse pass it, including the two equations read the wrong way round — the transcription error a reader is most likely to make, and one that leaves an exact inverse pair.


A second, DERIVED check sits beside the published one and is not redundant with it. Every GF(2)-linear functional on the field is `u -> Tr(c*u)` for a unique `c`, so the eight output bits are eight field elements; the test solves for them and asserts the structure a dual basis has — `c_0 = 1`, `c_j = c_1^j`, and `Tr(c_i * beta_j) = delta_ij` read through the other matrix. Measured, `c_1 = a^117`, which is not primitive (`gcd(117, 255) = 3`) and does not need to be. The transcription says these are CCSDS's matrices; the derivation says they are a dual basis at all, and would still catch a pair that was transcribed consistently wrong in both this file and the test.


Bit convention follows the rest of `ccsds_tm/`: **packed symbols**, one byte per R-S symbol, because a Reed-Solomon symbol IS a byte. That differs from the randomiser and the convolutional coder, which take unpacked bits — the boundary between the two is real and belongs to the frame assembler, not hidden inside a kernel.




**See also:** [**ccsds\_tm.h**](ccsds__tm_8h.md) for the randomiser, the ASM and the inner code. 


**See also:** [**rs/rs\_core.h**](rs__core_8h.md) for the code family this configures. 


**See also:** docs/design/reed-solomon.md for the decoder's algebra. 



    
## Public Attributes Documentation




### variable dp\_CCSDS\_TM\_RS 

_The five numbers 131.0-B-3 section 4.3 picks._ 
```C++
const dp_rs_code_t dp_CCSDS_TM_RS;
```



The field polynomial (4.3.3), the parity count (4.3.2c), and the roots' first index and stride (4.3.4). Everything the code _does_ comes from `rs/rs_core.h` reading this; nothing in that file knows what CCSDS is.


`test_ccsds_tm_rs.c` holds it to Annex G, which publishes every coefficient of the `g(x)` these five numbers produce — a value this repository cannot choose, and the only kind of check a code with a matched decoder cannot pass by agreeing with itself. 


        

<hr>
## Public Functions Documentation




### function dp\_ccsds\_tm\_rs\_codeword\_ok 

_Is this a valid codeword? — all 32 syndromes zero._ 
```C++
int dp_ccsds_tm_rs_codeword_ok (
    const uint8_t * codeword
) 
```



The DEFINING property of the code: a codeword polynomial evaluates to zero at every root of `g(x)`. Checking it needs no decoder and is not a round trip against the encoder's own logic, which is what makes it usable as a test oracle and, later, as a receiver's error detector.




**Parameters:**


* `codeword` 255 symbols in the dual basis: 223 information followed by 32 parity, exactly as transmitted. 



**Returns:**

Non-zero when every syndrome is zero. 





        

<hr>



### function dp\_ccsds\_tm\_rs\_conv\_to\_dual 

_Convert one symbol from the conventional basis to the dual basis._ 
```C++
uint8_t dp_ccsds_tm_rs_conv_to_dual (
    uint8_t u
) 
```



4.3.9.3, first equation: `[z0..z7] = [u7..u0] T`. The returned byte holds `z0` in its most significant bit, because 4.3.9.2 fixes `z0` as the first bit transmitted and this codebase writes MSB-first.




**Parameters:**


* `u` A symbol in the conventional basis, `u7` in the most significant bit; all 256 values are valid. 



**Returns:**

The same field element in the dual basis, `z0` in the most significant bit. 





        

<hr>



### function dp\_ccsds\_tm\_rs\_decode 

_Correct up to_ `E = 16` _symbol errors in one codeword, in place._
```C++
int dp_ccsds_tm_rs_decode (
    uint8_t * codeword
) 
```



The decode is `dp_rs_decode`'s; this transforms the codeword out of the dual basis on the way in and back on the way out (4.3.9, figure F-1). Correcting in the transmitted basis instead would produce a decoder that repairs its own encoder's output perfectly and interoperates with nothing — the same failure the field polynomial and the root stride each offer, and the reason this transform is not optional.


It either refuses or returns a codeword; see `dp_rs_decode` for what a refusal does and does not mean.




**Parameters:**


* `codeword` 255 symbols in the dual basis, corrected in place on success and left untouched on refusal. 



**Returns:**

Symbols corrected, 0 if the codeword was already valid, or -1 if it could not be decoded. 





        

<hr>



### function dp\_ccsds\_tm\_rs\_decode\_block 

_Decode an interleaved codeblock in place (4.3.5, 4.4.1)._ 
```C++
size_t dp_ccsds_tm_rs_decode_block (
    uint8_t * block,
    unsigned depth,
    dp_ccsds_tm_rs_block_rx_t * rx
) 
```



The mirror of [**dp\_ccsds\_tm\_rs\_encode\_block**](ccsds__tm__rs_8h.md#function-dp_ccsds_tm_rs_encode_block), over the same S1/S2 rotation — written once, here, so the two directions cannot come to disagree about which symbol belongs to which codeword. A rotated de-interleave is invisible against an all-zero payload, whose codewords are identical, so the test that pins this uses structured data.




**Parameters:**


* `block` `DP_CCSDS_TM_RS_N * depth` symbols, dual basis, corrected in place: both the information and the check sections of any codeword that was repaired. 
* `depth` Interleaving depth; 4.3.5.1 allows 1, 2, 3, 4, 5 and 8. 
* `rx` Receives the per-codeword outcomes; may be `NULL`. 



**Returns:**

The number of information symbols, `DP_CCSDS_TM_RS_K * depth`, or 0 if `depth` is not allowed. 





        

<hr>



### function dp\_ccsds\_tm\_rs\_dual\_to\_conv 

_Convert one symbol from the dual basis back to conventional._ 
```C++
uint8_t dp_ccsds_tm_rs_dual_to_conv (
    uint8_t z
) 
```



4.3.9.3, second equation, and the test holds it to that matrix as printed. Exact inverse of [**dp\_ccsds\_tm\_rs\_conv\_to\_dual**](ccsds__tm__rs_8h.md#function-dp_ccsds_tm_rs_conv_to_dual) across all 256 values — but note that inversion ALONE catches only a single mis-transcribed bit, never a wrong pair consistent with itself. The two checks that separate those are described at the top of this file.




**Parameters:**


* `z` A symbol in the dual basis, `z0` in the most significant bit (first transmitted); all 256 values are valid. 



**Returns:**

The same field element in the conventional basis, `u7` in the most significant bit. 





        

<hr>



### function dp\_ccsds\_tm\_rs\_encode 

_Encode one codeword: 223 information symbols in, 32 parity out._ 
```C++
void dp_ccsds_tm_rs_encode (
    const uint8_t * info,
    uint8_t * parity
) 
```



Both `info` and `parity` are in the **dual basis**, i.e. exactly what goes on the wire (4.3.9). The conventional-basis arithmetic and the pre/post transformation of figure F-1 happen inside.




**Parameters:**


* `info` 223 information symbols, in transmission order. 
* `parity` Receives 32 parity symbols, following the information. 




        

<hr>



### function dp\_ccsds\_tm\_rs\_encode\_block 

_Encode an interleaved codeblock (4.3.5, 4.4.1)._ 
```C++
size_t dp_ccsds_tm_rs_encode_block (
    const uint8_t * info,
    unsigned depth,
    uint8_t * out
) 
```



Depth `depth` means `depth` codewords are encoded in parallel, with switch S1 handing successive input symbols to successive encoders. Two consequences worth stating because they are what the tests assert:



* the information section comes out **unchanged** — 4.4.1 has S2 reassembling the information "in the same way as they entered", so only the check symbols are rearranged;
* `depth == 1` is the un-interleaved code, which 4.3.5.1 notes outright.




Interleaving is what makes the outer code burst-tolerant: a contiguous burst of `B` symbols lands as `ceil(B / depth)` errors in each codeword, so depth trades no rate at all for a `depth`-fold longer correctable burst.




**Parameters:**


* `info` `DP_CCSDS_TM_RS_K * depth` information symbols, dual basis. 
* `depth` Interleaving depth; 4.3.5.1 allows 1, 2, 3, 4, 5 and 8. 
* `out` Receives `DP_CCSDS_TM_RS_N * depth` symbols: the information verbatim, then `DP_CCSDS_TM_RS_2E * depth` interleaved check symbols. 



**Returns:**

The number of symbols written, or 0 if `depth` is not allowed. 





        

<hr>



### function dp\_ccsds\_tm\_rs\_generator 

_The 33 coefficients of_ `g(x)` _, in conventional representation._
```C++
const uint8_t * dp_ccsds_tm_rs_generator (
    void
) 
```



Exposed because Annex G publishes them, so a caller — or a test — can check this implementation against the standard rather than against itself. `g[i]` is the coefficient of `x^i`; the sequence is palindromic.




**Returns:**

Pointer to `DP_CCSDS_TM_RS_2E + 1` bytes, valid for the process lifetime. 





        

<hr>
## Macro Definition Documentation





### define DP\_CCSDS\_TM\_RS\_2E 

_Parity symbols per codeword,_ `2E` _(4.3.2c)._
```C++
#define DP_CCSDS_TM_RS_2E `32`
```




<hr>



### define DP\_CCSDS\_TM\_RS\_E 

_Correctable symbols per codeword (4.3.2d)._ 
```C++
#define DP_CCSDS_TM_RS_E `16`
```




<hr>



### define DP\_CCSDS\_TM\_RS\_K 

_Information symbols per codeword when_ `E = 16` _(4.3.2d)._
```C++
#define DP_CCSDS_TM_RS_K `223`
```




<hr>



### define DP\_CCSDS\_TM\_RS\_MAX\_DEPTH 

_Largest interleaving depth 4.3.5.1 allows._ 
```C++
#define DP_CCSDS_TM_RS_MAX_DEPTH `8`
```




<hr>



### define DP\_CCSDS\_TM\_RS\_N 

_Symbols per codeword,_ `n = 2^J - 1` _(4.3.2b)._
```C++
#define DP_CCSDS_TM_RS_N `255`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ccsds_tm/ccsds_tm_rs.h`

