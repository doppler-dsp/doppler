

# File bch\_core.h



[**FileList**](files.md) **>** [**bch**](dir_44016781fe1246283b85f718d7b0c64b.md) **>** [**bch\_core.h**](bch__core_8h.md)

[Go to the source code of this file](bch__core_8h_source.md)

_A BCH code that corrects one bit error, or only detects errors: the description, the encoder, the syndrome and the decoder._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_bch\_code\_t**](structdp__bch__code__t.md) <br>_A single-error-correcting BCH code, and how it is sent._  |
| struct | [**dp\_bch\_t**](structdp__bch__t.md) <br>_A code and the sizes that follow from it._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_bch\_decode**](#function-dp_bch_decode) (const [**dp\_bch\_t**](structdp__bch__t.md) \* bch, uint8\_t \* word, int correct) <br>_Decode a received codeword, in place._  |
|  void | [**dp\_bch\_encode**](#function-dp_bch_encode) (const [**dp\_bch\_t**](structdp__bch__t.md) \* bch, const uint8\_t \* info, uint8\_t \* check) <br>_Encode:_ `k` _information bits in, the rest of the codeword out._ |
|  int | [**dp\_bch\_init**](#function-dp_bch_init) ([**dp\_bch\_t**](structdp__bch__t.md) \* bch, const [**dp\_bch\_code\_t**](structdp__bch__code__t.md) \* c) <br>_Check_ `c` _and fill in the sizes that follow from it._ |
|  uint32\_t | [**dp\_bch\_syndrome**](#function-dp_bch_syndrome) (const [**dp\_bch\_t**](structdp__bch__t.md) \* bch, const uint8\_t \* word) <br>_The syndrome of a received codeword: its remainder by_ `g(x)` _._ |




























## Detailed Description


The code is a length, a generator polynomial and two facts about what is sent: which parity bits are inverted, and how many zeros follow them. This file holds that description once, so an encoder and a decoder cannot disagree about what the code is.


### Nothing here is CCSDS



The (63,56) code of CCSDS 231.0-B-4 is four numbers: `n` 63, `poly` 0xC5, `invert` 0x7F, `filler` 1. A Hamming code is four others.



### Conventions




* **Bits are unpacked**, one per byte in the LSB, as in `conv`. The other bits of a byte are ignored when read.
* **A codeword is `k` information bits, then the parity, then the filler**, index 0 first on the wire. Index `i` of the first `n` carries `x^(n-1-i)`.






**See also:** docs/design/bch.md for what the 231.0-B-4 code does with one, two and three [**Error codes**](group__errors.md). 




    
## Public Functions Documentation




### function dp\_bch\_decode 

_Decode a received codeword, in place._ 
```C++
int dp_bch_decode (
    const dp_bch_t * bch,
    uint8_t * word,
    int correct
) 
```



With `correct`, a syndrome that a single error can cause has that bit turned over. Three or more errors can look like one, and then the result is a wrong codeword: that is the code's own limit, and a CRC over the frame is what finds it. Two errors look like one only in a code whose `g(x)` has no factor `x + 1`, as a Hamming code's has none.




**Parameters:**


* `bch` An initialised code. 
* `word` `len` bits. Changed only when a bit is corrected. The filler is neither read nor written. 
* `correct` Non-zero corrects one error. Zero refuses every word that is not a codeword. 



**Returns:**

0 for a codeword, 1 when one bit was corrected, -1 when the word is refused. 





        

<hr>



### function dp\_bch\_encode 

_Encode:_ `k` _information bits in, the rest of the codeword out._
```C++
void dp_bch_encode (
    const dp_bch_t * bch,
    const uint8_t * info,
    uint8_t * check
) 
```



The parity is the remainder of `info(x) * x^parity` by `g(x)`, highest power first, inverted where the code says so. The filler follows it.




**Parameters:**


* `bch` An initialised code. 
* `info` `k` information bits, first sent first. 
* `check` Receives `len - k` bits: the parity, then the filler. It may be `info + k`. 




        

<hr>



### function dp\_bch\_init 

_Check_ `c` _and fill in the sizes that follow from it._
```C++
int dp_bch_init (
    dp_bch_t * bch,
    const dp_bch_code_t * c
) 
```



Refused: a polynomial with no `x^0` term, a length that leaves no information bit, an `invert` mask wider than the parity, and a code where two single errors have the same syndrome, because a decoder could not tell them apart. The last one happens when `n` is more than the order of `x` modulo `g(x)`. A smaller `n` is a shortened code and is accepted.


It takes `n` steps, one for each position.




**Parameters:**


* `bch` Receives the code and its sizes. 
* `c` The code. 



**Returns:**

Non-zero on success. Zero if `c` is refused, and then `bch` must not be used.



```C++
dp_bch_t bch;
const dp_bch_code_t hamming = { .n = 15, .poly = 0x13 };
if (!dp_bch_init (&bch, &hamming) || bch.k != 11)
  return 1;
```
 


        

<hr>



### function dp\_bch\_syndrome 

_The syndrome of a received codeword: its remainder by_ `g(x)` _._
```C++
uint32_t dp_bch_syndrome (
    const dp_bch_t * bch,
    const uint8_t * word
) 
```



The inverted parity bits are turned back first. Zero is what "is a
codeword" means. The filler is not read.




**Parameters:**


* `bch` An initialised code. 
* `word` `len` bits, as received. 



**Returns:**

The syndrome, bit `i` for `x^i`. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/bch/bch_core.h`

