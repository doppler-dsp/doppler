

# File ccsds\_tm.h



[**FileList**](files.md) **>** [**ccsds\_tm**](dir_755172a25247ef56b5f4144aad408377.md) **>** [**ccsds\_tm.h**](ccsds__tm_8h.md)

[Go to the source code of this file](ccsds__tm_8h_source.md)

_CCSDS TM channel coding — the transforms a transfer frame passes through on its way to symbols._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`
* `#include "doppler/conv/conv_core.h"`
* `#include "doppler/dp_syncword.h"`
* `#include "doppler/viterbi/viterbi_core.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_ccsds\_tm\_rand\_state\_t**](structdp__ccsds__tm__rand__state__t.md) <br>_A generator part-way through a run._  |
| struct | [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) <br>_A pseudo-randomiser: a maximal-length generator and its preset._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef [**dp\_syncword\_hit\_t**](structdp__syncword__hit__t.md) | [**dp\_ccsds\_tm\_asm\_hit\_t**](#typedef-dp_ccsds_tm_asm_hit_t)  <br>_Where an ASM was found, and in which polarity._  |




## Public Attributes

| Type | Name |
| ---: | :--- |
|  const [**dp\_conv\_code\_t**](structdp__conv__code__t.md) | [**dp\_CCSDS\_TM\_CONV**](#variable-dp_ccsds_tm_conv)  <br>_The CCSDS inner code, as a_ [_**dp\_conv\_code\_t**_](structdp__conv__code__t.md) _._ |
|  const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) | [**dp\_CCSDS\_TM\_RAND**](#variable-dp_ccsds_tm_rand)  <br>_The randomiser 131.0-B-6 10.4.1 requires: 131071 bits, degree 17._  |
|  const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) | [**dp\_CCSDS\_TM\_RAND\_LEGACY**](#variable-dp_ccsds_tm_rand_legacy)  <br>_The randomiser 10.4.2 keeps: 255 bits, degree 8._  |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_ccsds\_tm\_asm\_bits**](#function-dp_ccsds_tm_asm_bits) (uint8\_t \* out) <br>_Write the ASM as_ [_**DP\_CCSDS\_TM\_ASM\_BITS**_](ccsds__tm_8h.md#define-dp_ccsds_tm_asm_bits) _unpacked bits._ |
|  int | [**dp\_ccsds\_tm\_asm\_find**](#function-dp_ccsds_tm_asm_find) (const uint8\_t \* bits, size\_t n\_bits, unsigned max\_errors, [**dp\_ccsds\_tm\_asm\_hit\_t**](ccsds__tm_8h.md#typedef-dp_ccsds_tm_asm_hit_t) \* hit) <br>_Find the first ASM in a run of unpacked bits, either polarity._  |
|  int | [**dp\_ccsds\_tm\_rand\_init**](#function-dp_ccsds_tm_rand_init) ([**dp\_ccsds\_tm\_rand\_state\_t**](structdp__ccsds__tm__rand__state__t.md) \* s, const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) \* r) <br>_Load_ `r's` _preset, ready to emit its first bit._ |
|  const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) \* | [**dp\_ccsds\_tm\_rand\_select**](#function-dp_ccsds_tm_rand_select) (unsigned which) <br>_The randomiser a numeric choice names: 2 is 10.4.2's legacy one._  |
|  void | [**dp\_ccsds\_tm\_rand\_seq**](#function-dp_ccsds_tm_rand_seq) (uint8\_t \* out, size\_t n) <br>_Generate the first_ `n` _bits of the randomiser sequence._ |
|  int | [**dp\_ccsds\_tm\_rand\_seq\_with**](#function-dp_ccsds_tm_rand_seq_with) (const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) \* r, uint8\_t \* out, size\_t n) <br>[_**dp\_ccsds\_tm\_rand\_seq**_](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_seq) _with a chosen randomiser._ |
|  uint8\_t | [**dp\_ccsds\_tm\_rand\_step**](#function-dp_ccsds_tm_rand_step) ([**dp\_ccsds\_tm\_rand\_state\_t**](structdp__ccsds__tm__rand__state__t.md) \* s) <br>_Emit one bit and advance._  |
|  void | [**dp\_ccsds\_tm\_randomise**](#function-dp_ccsds_tm_randomise) (uint8\_t \* bits, size\_t n) <br>_Apply the CCSDS pseudo-randomiser to a bit run, in place._  |
|  int | [**dp\_ccsds\_tm\_randomise\_with**](#function-dp_ccsds_tm_randomise_with) (const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) \* r, uint8\_t \* bits, size\_t n) <br>[_**dp\_ccsds\_tm\_randomise**_](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise) _with a chosen randomiser._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_ccsds\_tm\_conv\_max\_out**](#function-dp_ccsds_tm_conv_max_out) (size\_t n) <br>_Symbols the CCSDS inner code writes for_ `n` _input bits._ |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CCSDS\_TM\_ASM**](ccsds__tm_8h.md#define-dp_ccsds_tm_asm)  `0x1ACFFC1DuL`<br>_The CCSDS Attached Sync Marker,_ `0x1ACFFC1D` _._ |
| define  | [**DP\_CCSDS\_TM\_ASM\_BITS**](ccsds__tm_8h.md#define-dp_ccsds_tm_asm_bits)  `32`<br>_Length of_ [_**DP\_CCSDS\_TM\_ASM**_](ccsds__tm_8h.md#define-dp_ccsds_tm_asm) _in bits._ |
| define  | [**DP\_CCSDS\_TM\_CONV\_K**](ccsds__tm_8h.md#define-dp_ccsds_tm_conv_k)  `7`<br>_Constraint length of the inner code (3.3.1): 7._  |
| define  | [**DP\_CCSDS\_TM\_RAND\_PERIOD**](ccsds__tm_8h.md#define-dp_ccsds_tm_rand_period)  `131071`<br>_Period of the DEFAULT sequence, in bits (10.4.1)._  |

## Detailed Description


This is the coding layer doppler did not have. Nothing in the tree encoded anything before it: no convolutional code, no Reed-Solomon, no interleaver and no randomiser, which is the gap between a test-vector generator and a link waveform.


### Normative references




* **CCSDS 131.0-B-6**, _TM Synchronization and Channel Coding_, Blue Book, April 2026 (errata corrected 1) — the current issue.
* **CCSDS 130.1-G-3**, _TM Synchronization and Channel Coding—Summary of Concept and Rationale_, Green Book, June 2020 — the rationale, and three issues behind the Blue Book it explains.




Most section numbers below are still cited from **131.0-B-3** (September 2017), which is the issue this component was written against. That is a known debt, tracked as gh-865, and it is exactly what the next paragraph warns about: **a section number is not a value to trust across an issue.**


B-6 has been read, and the numbers moved while the content did not — 4.3.9 became 5.3.9, 4.4.1 became 5.4.1, 4.4.2 became 5.3.8.2, while figure 9-1 and section 10.3 held. What was checked against it directly and found unchanged: both dual-basis matrices, the sync marker pattern, the legacy randomiser's published prefix, and the field polynomial.


Two things B-6 DID change, and only one is adopted here:



* **the randomiser default is now the 131071-bit sequence** (10.4.1), and the 255-bit one is kept only "for backward compatibility with legacy
  systems" (10.4.2). Both ship; see [**dp\_CCSDS\_TM\_RAND**](ccsds__tm_8h.md#variable-dp_ccsds_tm_rand).
* **the ASM is called the CSM** (Code Sync Marker) throughout. The pattern is unchanged; the naming here is not, and renaming reaches a CLI flag and a Python surface. gh-865.




CCSDS is the prototype because one frame exercises every element at once, and because its stages disagree about what they cover — which is the property a fixed pipeline cannot express:



```C++
transfer frame
  -> RS(255,223) E=16, interleave depth I   expands, interleaves  (4.3)
  -> pseudo-randomiser                      length-preserving     (10)
  -> ASM 0x1ACFFC1D prepended               NOT randomised        (9)
  -> convolutional K=7 r=1/2                expands               (4.1)
```



The ASM is the reason the assembler reports a span per stage ([**dp\_ccsds\_tm\_frame\_layout\_t**](structdp__ccsds__tm__frame__layout__t.md), in [**ccsds\_tm\_frame.h**](ccsds__tm__frame_8h.md)) rather than a stage order. The randomiser is scoped to "the codeblock, codeword, or Transfer Frame" (10.4.2) and the ASM merely _precedes_ the codeblock (9.4.1), so it falls outside — stated outright in a NOTE: \*"The ASM was not randomized and is
not derandomized."\* A chain of optional stages applied to "the frame" is therefore wrong at exactly one stage boundary and right everywhere else.


That one boundary is worth the care: 8.2.2.2's NOTE, discussing the LDPC CSM, contains the phrase "the ASM is randomized", which reads as the opposite. It is loose wording about why a CSM and an ASM pattern do not collide at the codeblock synchronization level, and the two explicit NOTEs govern. A convention this easy to read backwards is exactly the kind a round-trip test agrees with and a published vector refuses.


**Every kernel here is falsified by a published vector, not by a round trip.** Encode-then-decode agrees with itself for a great many wrong implementations — a mis-ordered tap, a swapped generator polynomial, the wrong field representation — because the decoder inverts whatever the encoder did. The check that bites is the one the standard prints.


Bit convention: every function here takes and returns **unpacked** bits, one per byte in the LSB, which is what `dp_wfm_frame_assemble`, `dp_crc16_ccitt` and the spreader already pass around. Packed byte streams are a separate (and wanted) representation; conflating them silently is how MSB-first came to be hardcoded in three places that agree by luck.




**See also:** [**ccsds\_tm\_frame.h**](ccsds__tm__frame_8h.md) for the assembler, which is where the four stages meet and where the packed/unpacked boundary is crossed. 




    
## Public Types Documentation




### typedef dp\_ccsds\_tm\_asm\_hit\_t 

_Where an ASM was found, and in which polarity._ 
```C++
typedef dp_syncword_hit_t dp_ccsds_tm_asm_hit_t;
```



An alias for [**dp\_syncword\_hit\_t**](structdp__syncword__hit__t.md) rather than a struct of its own: two declarations of the same three fields are two things that can drift, and the polarity flag in particular is one a caller reads across the boundary between the general search and this configuration of it.


`inverted` is not a curiosity. A BPSK carrier recovered by a loop with a 180-degree ambiguity delivers the whole stream complemented, and the marker is the only thing in a CADU that can say so — the randomiser does not cover it, so it looks the same in every frame and in exactly one polarity. 


        

<hr>
## Public Attributes Documentation




### variable dp\_CCSDS\_TM\_CONV 

_The CCSDS inner code, as a_ [_**dp\_conv\_code\_t**_](structdp__conv__code__t.md) _._
```C++
const dp_conv_code_t dp_CCSDS_TM_CONV;
```



131.0-B-3 section 3.3.1: the non-systematic rate-1/2 K = 7 code with `G1 = 1111001` (171 octal), `G2 = 1011011` (133 octal), and — the part that is easy to miss — **symbol inversion on the output path of G2**, which is why `invert` is `0x2` and not `0`.


This is a **configuration, not an implementation**: `dp_conv_encode` and `dp_viterbi_decode` do the work and neither knows anything about CCSDS. A standard choosing a code is a different fact from the code existing, and keeping them apart is what stops the polynomials from being written down twice — once in an encoder and once in a decoder, where the inversion is exactly the detail that would drift.


`test_ccsds_tm_conv.c` holds it to the standard's printed impulse response: C1 must trace `G1`, and C2 the **complement** of `G2`.



```C++
dp_conv_enc_t s;
dp_conv_enc_init (&s);
dp_conv_encode (&s, &dp_CCSDS_TM_CONV, bits, n, sym, sizeof sym);
```
 


        

<hr>



### variable dp\_CCSDS\_TM\_RAND 

_The randomiser 131.0-B-6 10.4.1 requires: 131071 bits, degree 17._ 
```C++
const dp_ccsds_tm_rand_t dp_CCSDS_TM_RAND;
```



`h(x) = x^17 + x^14 + 1`, preset `11000111000111000`, and it is the `shall`. \*\*This is the default and what [**dp\_ccsds\_tm\_randomise**](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise) applies.\*\*


The preset is loaded so the LAST bit of that printed string is emitted FIRST — the string reads along the register in figure 10-2, and the stage that leaves first is the far end. Nothing forced that question before, because the legacy preset is all ones and reads the same either way; the published 40-bit prefix is what settles it, and is what `test_ccsds_tm_rand.c` holds it to. 


        

<hr>



### variable dp\_CCSDS\_TM\_RAND\_LEGACY 

_The randomiser 10.4.2 keeps: 255 bits, degree 8._ 
```C++
const dp_ccsds_tm_rand_t dp_CCSDS_TM_RAND_LEGACY;
```



`h(x) = x^8 + x^7 + x^5 + x^3 + 1`, preset all ones — what every issue through B-3 specified outright, and what B-6 keeps only \*"for backward
compatibility with legacy systems"\*.


B-6 says why it stopped being the default, and it is a link-budget matter rather than a coding one: the short period \*"may introduce
spectral lines at 1/255 of the symbol rate"\* and \*"could not guarantee
full compliance with ITU power flux density limits"\*. Reach for it to talk to something old, not to build something new. 


        

<hr>
## Public Functions Documentation




### function dp\_ccsds\_tm\_asm\_bits 

_Write the ASM as_ [_**DP\_CCSDS\_TM\_ASM\_BITS**_](ccsds__tm_8h.md#define-dp_ccsds_tm_asm_bits) _unpacked bits._
```C++
void dp_ccsds_tm_asm_bits (
    uint8_t * out
) 
```



Figure 9-1 numbers the first transmitted bit of the marker as the most significant bit of `0x1A`, so `out[0]` is that bit and `out[31]` is the least significant bit of `0x1D`.


It is a function rather than a table because the marker is wanted at both ends — the assembler prepends it, a receiver correlates against it — and an MSB-first expansion written out twice is a transcription that can disagree with itself. One expression, one direction.




**Parameters:**


* `out` Receives [**DP\_CCSDS\_TM\_ASM\_BITS**](ccsds__tm_8h.md#define-dp_ccsds_tm_asm_bits) bits, one per byte. 




        

<hr>



### function dp\_ccsds\_tm\_asm\_find 

_Find the first ASM in a run of unpacked bits, either polarity._ 
```C++
int dp_ccsds_tm_asm_find (
    const uint8_t * bits,
    size_t n_bits,
    unsigned max_errors,
    dp_ccsds_tm_asm_hit_t * hit
) 
```



`dp_syncword_search` configured with [**DP\_CCSDS\_TM\_ASM**](ccsds__tm_8h.md#define-dp_ccsds_tm_asm) — the standard picks the pattern, and the search is not the standard's. Everything about the search itself, including why it reports the FIRST offset under threshold rather than the best one, is documented there.


\*\*Choose `max_errors` against the search window, not the marker length.\*\* Half of 32 is 16, so 8 sounds safe, and 8 finds the marker at its true offset only 58 % of the time on a stream with no channel errors at all (doppler#897). Call `dp_syncword_max_errors` with the window the synchroniser actually reads, or reach for the numbers the certification measured for this marker: \*\*`t = 4` survives both tails, and `t = 6` if the link is bad\*\* — over the 96-bit lead-in §2.3 used.




**Parameters:**


* `bits` Unpacked bits, one per byte. 
* `n_bits` Number of bits. 
* `max_errors` Largest tolerated Hamming distance, in bits. 
* `hit` Receives the location; untouched when nothing matched. 



**Returns:**

Non-zero if a marker was found.



```C++
uint8_t       cadu[32 + 64] = { 0 };
dp_ccsds_tm_asm_hit_t hit;
dp_ccsds_tm_asm_bits (cadu);
if (dp_ccsds_tm_asm_find (cadu, sizeof cadu, 4u, &hit))
  printf ("marker at bit %zu\n", hit.offset);   // marker at bit 0
```
 


        

<hr>



### function dp\_ccsds\_tm\_rand\_init 

_Load_ `r's` _preset, ready to emit its first bit._
```C++
int dp_ccsds_tm_rand_init (
    dp_ccsds_tm_rand_state_t * s,
    const dp_ccsds_tm_rand_t * r
) 
```





**Parameters:**


* `s` Receives the state. 
* `r` The randomiser, e.g. [**dp\_CCSDS\_TM\_RAND**](ccsds__tm_8h.md#variable-dp_ccsds_tm_rand). `NULL` is refused, never read as the default: it is what [**dp\_ccsds\_tm\_rand\_select**](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_select) returns for a generator B-6 does not define. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID for `NULL` (`s` is not written). 





        

<hr>



### function dp\_ccsds\_tm\_rand\_select 

_The randomiser a numeric choice names: 2 is 10.4.2's legacy one._ 
```C++
const dp_ccsds_tm_rand_t * dp_ccsds_tm_rand_select (
    unsigned which
) 
```



B-6 specifies two generators, so every place that carries the choice as a number  a frame description's randomise stage (`depth`) and `dp_ccsds_tm_frame_cfg_t.randomise`  reads it here, and one value cannot mean two sequences (doppler#1609):



|which   |generator    |
|-----|-----|
|0   |[**dp\_CCSDS\_TM\_RAND**](ccsds__tm_8h.md#variable-dp_ccsds_tm_rand)  a stage's UNSET depth reads as the default    |
|1   |[**dp\_CCSDS\_TM\_RAND**](ccsds__tm_8h.md#variable-dp_ccsds_tm_rand) (10.4.1)    |
|2   |[**dp\_CCSDS\_TM\_RAND\_LEGACY**](ccsds__tm_8h.md#variable-dp_ccsds_tm_rand_legacy) (10.4.2)    |
|anything else   |NULL: B-6 defines no such generator   |






NULL is a REFUSAL, and it stays one downstream: [**dp\_ccsds\_tm\_randomise\_with**](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise_with), [**dp\_ccsds\_tm\_rand\_seq\_with**](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_seq_with) and [**dp\_ccsds\_tm\_rand\_init**](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_init) refuse it too (DP\_ERR\_INVALID) rather than read it as the default, which would be exactly the reinterpretation this exists to stop (doppler#1633). The description's randomise stage refuses its unit (so `dp_wfm_frame_assemble` and `dp_wfm_frame_check` refuse the frame), and dp\_ccsds\_tm\_frame\_layout refuses a cfg `randomise` outside 0..2 before asking.




**Parameters:**


* `which` 0 or 1 for 10.4.1, 2 for 10.4.2. 



**Returns:**

The generator, or NULL for a value that names none.



```C++
uint8_t bits[8] = { 0 };
dp_ccsds_tm_randomise_with (dp_ccsds_tm_rand_select (2), bits, 8);
// bits == 1 1 1 1 1 1 1 1: the legacy sequence's first octet, FF
```
 


        

<hr>



### function dp\_ccsds\_tm\_rand\_seq 

_Generate the first_ `n` _bits of the randomiser sequence._
```C++
void dp_ccsds_tm_rand_seq (
    uint8_t * out,
    size_t n
) 
```



Exposed separately because the sequence itself is what CCSDS 131.0-B publishes (`FF 48 0E C0 9A ...`), so this is the surface a vector test can check directly rather than inferring it from a XOR.




**Parameters:**


* `out` Receives `n` unpacked bits. 
* `n` Number of bits to generate. 




        

<hr>



### function dp\_ccsds\_tm\_rand\_seq\_with 

[_**dp\_ccsds\_tm\_rand\_seq**_](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_seq) _with a chosen randomiser._
```C++
int dp_ccsds_tm_rand_seq_with (
    const dp_ccsds_tm_rand_t * r,
    uint8_t * out,
    size_t n
) 
```





**Parameters:**


* `r` The randomiser. `NULL` is refused, never read as the default  the default is [**dp\_ccsds\_tm\_rand\_seq**](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_seq). 
* `out` Receives `n` unpacked bits. 
* `n` Number of bits to generate. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID for `NULL` (`out` untouched). 





        

<hr>



### function dp\_ccsds\_tm\_rand\_step 

_Emit one bit and advance._ 
```C++
uint8_t dp_ccsds_tm_rand_step (
    dp_ccsds_tm_rand_state_t * s
) 
```





**Parameters:**


* `s` A state from [**dp\_ccsds\_tm\_rand\_init**](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_init). 



**Returns:**

The next sequence bit, 0 or 1. 





        

<hr>



### function dp\_ccsds\_tm\_randomise 

_Apply the CCSDS pseudo-randomiser to a bit run, in place._ 
```C++
void dp_ccsds_tm_randomise (
    uint8_t * bits,
    size_t n
) 
```



Applies [**dp\_CCSDS\_TM\_RAND**](ccsds__tm_8h.md#variable-dp_ccsds_tm_rand) — 131.0-B-6 section 10.4.1's degree-17 generator, `h(x) = x^17 + x^14 + 1`, preset `11000111000111000`, period 131071 — XORed bit-for-bit onto the data. It is its own inverse, so the receive side calls the same function. Use [**dp\_ccsds\_tm\_randomise\_with**](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise_with) to reach 10.4.2's legacy degree-8 sequence instead; the two are not interchangeable on the wire.


(This docblock described the LEGACY generator — 8 stages, all-ones preset, 255-bit period — until the `ccsds_tm` certification read it against the code. Every one of those three facts belonged to the other randomiser, and the difference is not academic: measured, the legacy sequence puts a 91 dB line at 1/255 of the symbol rate on constant data where this one puts none, which is precisely why B-6 demoted it. See `src/doppler/tests/validation/ccsds_tm/results.md` §2.4.)


Two properties a caller can get wrong: the generator is **reloaded from its preset at the start of each** codeblock, codeword or Transfer Frame (10.4.3) — not once per stream — and the sequence **repeats after its period**. Both are handled here because this function owns a whole run; a caller that chunks its data and calls this per chunk would restart the sequence at every chunk boundary and produce a frame no receiver can derandomise.


Its ABSENCE is a measurement hazard rather than a missing feature: a PN payload is already maximally random, so a test built on one cannot tell a present randomiser from a missing one. A run of constant data can, which is why the test for this uses zeros.




**Parameters:**


* `bits` Unpacked bits (one per byte, LSB); modified in place. 
* `n` Number of bits.


```C++
uint8_t frame[1784] = { 0 };
dp_ccsds_tm_randomise (frame, sizeof frame);   // now the published sequence
dp_ccsds_tm_randomise (frame, sizeof frame);   // ...and back to zeros
```
 


        

<hr>



### function dp\_ccsds\_tm\_randomise\_with 

[_**dp\_ccsds\_tm\_randomise**_](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise) _with a chosen randomiser._
```C++
int dp_ccsds_tm_randomise_with (
    const dp_ccsds_tm_rand_t * r,
    uint8_t * bits,
    size_t n
) 
```





**Parameters:**


* `r` The randomiser. `NULL` is refused, never read as the default  the default is [**dp\_ccsds\_tm\_randomise**](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise). 
* `bits` Unpacked bits (one per byte, LSB); modified in place. 
* `n` Number of bits. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID for `NULL` (`bits` untouched). 





        

<hr>
## Public Static Functions Documentation




### function dp\_ccsds\_tm\_conv\_max\_out 

_Symbols the CCSDS inner code writes for_ `n` _input bits._
```C++
static inline size_t dp_ccsds_tm_conv_max_out (
    size_t n
) 
```




<hr>
## Macro Definition Documentation





### define DP\_CCSDS\_TM\_ASM 

_The CCSDS Attached Sync Marker,_ `0x1ACFFC1D` _._
```C++
#define DP_CCSDS_TM_ASM `0x1ACFFC1DuL`
```



32 bits, transmitted MSB-first, prepended AFTER randomisation. A receiver correlates against it to find the frame, which is precisely why it must not be randomised — it has to look the same in every frame. 


        

<hr>



### define DP\_CCSDS\_TM\_ASM\_BITS 

_Length of_ [_**DP\_CCSDS\_TM\_ASM**_](ccsds__tm_8h.md#define-dp_ccsds_tm_asm) _in bits._
```C++
#define DP_CCSDS_TM_ASM_BITS `32`
```




<hr>



### define DP\_CCSDS\_TM\_CONV\_K 

_Constraint length of the inner code (3.3.1): 7._ 
```C++
#define DP_CCSDS_TM_CONV_K `7`
```



`K - 1` is the encoder's memory in bits, and that is the quantity a caller reasons with: it is how far into a frame a restarted register can still be wrong, and how much of a stream a decoder needs before its state is determined by the data rather than by where it started. 


        

<hr>



### define DP\_CCSDS\_TM\_RAND\_PERIOD 

_Period of the DEFAULT sequence, in bits (10.4.1)._ 
```C++
#define DP_CCSDS_TM_RAND_PERIOD `131071`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ccsds_tm/ccsds_tm.h`

