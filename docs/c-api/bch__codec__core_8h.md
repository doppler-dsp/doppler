

# File bch\_codec\_core.h



[**FileList**](files.md) **>** [**bch\_codec**](dir_f032c55a614eea04d088b91bfe73516f.md) **>** [**bch\_codec\_core.h**](bch__codec__core_8h.md)

[Go to the source code of this file](bch__codec__core_8h_source.md)

_A BCH codec that corrects a single bit error, as an object over_ `bch` _._[More...](#detailed-description)

* `#include "doppler/bch/bch_core.h"`
* `#include "doppler/clib_common.h"`
* `#include "doppler/jm_perf.h"`
* `#include <stdbool.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) <br>_One code, and whether its decoder corrects._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* | [**dp\_bch\_codec\_create**](#function-dp_bch_codec_create) (uint32\_t n, uint32\_t poly, uint32\_t invert, uint32\_t filler, bool correct) <br>_A BCH code that corrects a single bit error, or only detects errors._  |
|  int | [**dp\_bch\_codec\_decode**](#function-dp_bch_codec_decode) ([**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state, uint8\_t \* codeword, size\_t codeword\_len) <br>_Decode one received codeword, IN PLACE._  |
|  void | [**dp\_bch\_codec\_destroy**](#function-dp_bch_codec_destroy) ([**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state) <br>_Destroy a codec and release all memory._  |
|  size\_t | [**dp\_bch\_codec\_encode**](#function-dp_bch_codec_encode) ([**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state, const uint8\_t \* in, size\_t n\_in, uint8\_t \* out, size\_t max\_out) <br>_Encode_ `k` _information bits into the_`length` _bits that are sent._ |
|  size\_t | [**dp\_bch\_codec\_encode\_max\_out**](#function-dp_bch_codec_encode_max_out) ([**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state, size\_t n\_in) <br>_Bits_ [_**dp\_bch\_codec\_encode()**_](bch__codec__core_8h.md#function-dp_bch_codec_encode) _writes: a whole codeword,_`length` _._ |
|  bool | [**dp\_bch\_codec\_get\_correct**](#function-dp_bch_codec_get_correct) (const [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state) <br>_Whether the decoder corrects one error or only detects._  |
|  size\_t | [**dp\_bch\_codec\_get\_k**](#function-dp_bch_codec_get_k) (const [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state) <br>_Information bits in a codeword._  |
|  size\_t | [**dp\_bch\_codec\_get\_length**](#function-dp_bch_codec_get_length) (const [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state) <br>_Bits sent for one codeword, the filler included._  |
|  size\_t | [**dp\_bch\_codec\_get\_n**](#function-dp_bch_codec_get_n) (const [**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state) <br>_Bits in a codeword, without the filler._  |
|  int | [**dp\_bch\_codec\_syndrome**](#function-dp_bch_codec_syndrome) ([**dp\_bch\_codec\_state\_t**](structdp__bch__codec__state__t.md) \* state, const uint8\_t \* codeword, size\_t codeword\_len) <br>_The syndrome of one received codeword: zero for a codeword._  |




























## Detailed Description


`bch` owns the code: the description, the encoder, the syndrome and the decoder. This owns one code together with the choice to correct or only detect, checks the lengths a caller hands it, and calls `bch` for all the arithmetic.


Bits are unpacked, one per byte. There is no running state: every call stands alone, so there is nothing to reset or to save.


Lifecycle: `create -> [encode / decode / syndrome]* -> destroy`.




**See also:** [**bch/bch\_core.h**](bch__core_8h.md) for the code description and the arithmetic. 


**See also:** docs/design/bch.md for what the code does with one, two and three [**Error codes**](group__errors.md). 



    
## Public Functions Documentation




### function dp\_bch\_codec\_create 

_A BCH code that corrects a single bit error, or only detects errors._ 
```C++
dp_bch_codec_state_t * dp_bch_codec_create (
    uint32_t n,
    uint32_t poly,
    uint32_t invert,
    uint32_t filler,
    bool correct
) 
```



Other BCH codes correct two errors or more. This is not a decoder for those.


With no arguments it is the (63,56) code of CCSDS 231.0-B-4, sent as 64 bits, and it corrects. The four numbers describe one code together: for another code, give all four.




**Parameters:**


* `n` Bits in a codeword, without the filler. 
* `poly` The generator `g(x)`: bit `i` is `x**i`, top bit included. Its degree is the number of parity bits. 
* `invert` Bit `i` set: the parity bit of `x**i` is sent inverted. 
* `filler` Zeros sent after the parity. 
* `correct` True corrects one error in a codeword. False only detects. 



**Returns:**

Heap-allocated state, or NULL if the numbers are not a usable code: see [**dp\_bch\_init()**](bch__core_8h.md#function-dp_bch_init). 




**Note:**

Caller must call [**dp\_bch\_codec\_destroy()**](bch__codec__core_8h.md#function-dp_bch_codec_destroy) when done.



```C++
>>> from doppler.coding import Bch
>>> code = Bch()                       # CCSDS 231.0-B-4
>>> code.n, code.k, code.length
(63, 56, 64)
>>> hamming = Bch(n=15, poly=0x13, invert=0, filler=0)
>>> hamming.n, hamming.k, hamming.length
(15, 11, 15)
```
 


        

<hr>



### function dp\_bch\_codec\_decode 

_Decode one received codeword, IN PLACE._ 
```C++
int dp_bch_codec_decode (
    dp_bch_codec_state_t * state,
    uint8_t * codeword,
    size_t codeword_len
) 
```



The information is the first `k` bits of the word afterwards. A word with three or more errors can be corrected to a wrong codeword, so check a CRC over the whole message as well.




**Parameters:**


* `state` The codec. 
* `codeword` `length` bits, as received. Changed only when a bit is corrected. 
* `codeword_len` Number of bits in `codeword`. 



**Returns:**

0 for a codeword, 1 when one bit was corrected, -1 when the word is refused, -2 when `codeword_len` is not `length`.



```C++
>>> import numpy as np
>>> from doppler.coding import Bch
>>> code = Bch()
>>> sent = code.encode(np.ones(code.k, np.uint8))
>>> word = sent.copy()
>>> word[7] ^= 1                       # one error: corrected
>>> code.decode(word), bool((word == sent).all())
(1, True)
>>> word[[7, 30]] ^= 1                 # two: refused, bits left alone
>>> code.decode(word)
-1
>>> word[30] ^= 1
>>> Bch(correct=False).decode(word)    # detecting only, one is refused
-1
```
 


        

<hr>



### function dp\_bch\_codec\_destroy 

_Destroy a codec and release all memory._ 
```C++
void dp_bch_codec_destroy (
    dp_bch_codec_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_bch\_codec\_encode 

_Encode_ `k` _information bits into the_`length` _bits that are sent._
```C++
size_t dp_bch_codec_encode (
    dp_bch_codec_state_t * state,
    const uint8_t * in,
    size_t n_in,
    uint8_t * out,
    size_t max_out
) 
```



The information bits come first and unchanged, then the parity, then the filler.




**Parameters:**


* `state` The codec. 
* `in` Exactly `k` bits, one per element, first sent first. 
* `n_in` Number of bits in `in`. 
* `out` Receives `length` bits; may be `in`. 
* `max_out` Capacity of `out`. 



**Returns:**

`length`, or 0 if `n_in` is not `k` or `out` is too small.



```C++
>>> import numpy as np
>>> from doppler.coding import Bch
>>> code = Bch()
>>> bits = np.ones(code.k, np.uint8)
>>> word = code.encode(bits)
>>> word.size, code.decode(word)
(64, 0)
```
 


        

<hr>



### function dp\_bch\_codec\_encode\_max\_out 

_Bits_ [_**dp\_bch\_codec\_encode()**_](bch__codec__core_8h.md#function-dp_bch_codec_encode) _writes: a whole codeword,_`length` _._
```C++
size_t dp_bch_codec_encode_max_out (
    dp_bch_codec_state_t * state,
    size_t n_in
) 
```





**Parameters:**


* `state` Must be non-NULL. 
* `n_in` Ignored: a codeword has one length. 



**Returns:**

`length`, in bits. 





        

<hr>



### function dp\_bch\_codec\_get\_correct 

_Whether the decoder corrects one error or only detects._ 
```C++
bool dp_bch_codec_get_correct (
    const dp_bch_codec_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

As passed to [**dp\_bch\_codec\_create()**](bch__codec__core_8h.md#function-dp_bch_codec_create). 





        

<hr>



### function dp\_bch\_codec\_get\_k 

_Information bits in a codeword._ 
```C++
size_t dp_bch_codec_get_k (
    const dp_bch_codec_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`k`, which is `n` less the degree of `g(x)`. 





        

<hr>



### function dp\_bch\_codec\_get\_length 

_Bits sent for one codeword, the filler included._ 
```C++
size_t dp_bch_codec_get_length (
    const dp_bch_codec_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`n + filler`. 





        

<hr>



### function dp\_bch\_codec\_get\_n 

_Bits in a codeword, without the filler._ 
```C++
size_t dp_bch_codec_get_n (
    const dp_bch_codec_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

`n`. 





        

<hr>



### function dp\_bch\_codec\_syndrome 

_The syndrome of one received codeword: zero for a codeword._ 
```C++
int dp_bch_codec_syndrome (
    dp_bch_codec_state_t * state,
    const uint8_t * codeword,
    size_t codeword_len
) 
```





**Parameters:**


* `state` The codec. 
* `codeword` `length` bits, as received. 
* `codeword_len` Number of bits in `codeword`. 



**Returns:**

The remainder by `g(x)`, bit `i` for `x**i`, or -2 when `codeword_len` is not `length`.



```C++
>>> import numpy as np
>>> from doppler.coding import Bch
>>> code = Bch()
>>> word = code.encode(np.zeros(code.k, np.uint8))
>>> code.syndrome(word)
0
>>> word[code.n - 1] ^= 1              # the parity bit of x**0
>>> code.syndrome(word)
1
```
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/bch_codec/bch_codec_core.h`

