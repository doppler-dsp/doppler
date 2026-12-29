

# File ccsds\_tc.h



[**FileList**](files.md) **>** [**ccsds\_tc**](dir_4972b4834bf20d5993f2297de0d4ecdb.md) **>** [**ccsds\_tc.h**](ccsds__tc_8h.md)

[Go to the source code of this file](ccsds__tc_8h_source.md)

_What CCSDS 231.0-B-4 picks for the uplink: its BCH code, its randomizer, and the sequences that start and end a transmission._ [More...](#detailed-description)

* `#include "doppler/bch/bch_core.h"`
* `#include "doppler/ccsds_tm/ccsds_tm.h"`
* `#include "doppler/wfm/wfm_frame.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  const [**dp\_bch\_code\_t**](structdp__bch__code__t.md) | [**dp\_CCSDS\_TC\_BCH**](#variable-dp_ccsds_tc_bch)  <br>_The (63,56) BCH code, sent as 64 bits (3.2, 3.3)._  |
|  const [**dp\_ccsds\_tm\_rand\_t**](structdp__ccsds__tm__rand__t.md) | [**dp\_CCSDS\_TC\_RAND**](#variable-dp_ccsds_tc_rand)  <br>_The randomizer (6.2), for_ [_**dp\_ccsds\_tm\_randomise\_with**_](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise_with) _._ |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_ccsds\_tc\_frame\_describe**](#function-dp_ccsds_tc_frame_describe) (size\_t frame\_len, const uint8\_t \* frame\_bits, [**dp\_wfm\_frame\_desc\_t**](structdp__wfm__frame__desc__t.md) \* out) <br>_Describe one coded uplink transmission._  |
|  void | [**dp\_ccsds\_tc\_frame\_ops**](#function-dp_ccsds_tc_frame_ops) ([**dp\_wfm\_frame\_ops\_t**](structdp__wfm__frame__ops__t.md) \* out, int correct) <br>_The kernels a described CCSDS frame is made and read with._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_CCSDS\_TC\_FRAME\_MAX**](ccsds__tc_8h.md#define-dp_ccsds_tc_frame_max)  `1024u`<br>_Octets in the longest transfer frame, the CRC's two included: its length field has 10 bits._  |
| define  | [**DP\_CCSDS\_TC\_RAND\_DEPTH**](ccsds__tc_8h.md#define-dp_ccsds_tc_rand_depth)  `3u`<br>_The_ `depth` _of a_`DP_WFM_STAGE_RANDOMISE` _that names_[_**dp\_CCSDS\_TC\_RAND**_](ccsds__tc_8h.md#variable-dp_ccsds_tc_rand) _. 0 to 2 are the downlink's (_[_**dp\_ccsds\_tm\_rand\_select**_](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_select) _)._ |
| define  | [**DP\_CCSDS\_TC\_START\_BITS**](ccsds__tc_8h.md#define-dp_ccsds_tc_start_bits)  `16u`<br>_Bits in_ [_**DP\_CCSDS\_TC\_START\_SEQ**_](ccsds__tc_8h.md#define-dp_ccsds_tc_start_seq) _._ |
| define  | [**DP\_CCSDS\_TC\_START\_SEQ**](ccsds__tc_8h.md#define-dp_ccsds_tc_start_seq)  `0xEB90u`<br>_The start sequence with BCH, sent from its most significant bit (5.2.2.2). It is not coded._  |
| define  | [**DP\_CCSDS\_TC\_TAIL\_BITS**](ccsds__tc_8h.md#define-dp_ccsds_tc_tail_bits)  `64u`<br>_Bits in_ [_**DP\_CCSDS\_TC\_TAIL\_SEQ**_](ccsds__tc_8h.md#define-dp_ccsds_tc_tail_seq) _._ |
| define  | [**DP\_CCSDS\_TC\_TAIL\_SEQ**](ccsds__tc_8h.md#define-dp_ccsds_tc_tail_seq)  `UINT64\_C (0xC5C5C5C5C5C5C579)`<br>_The tail sequence with BCH, sent from its most significant bit (5.2.4.1)._  |

## Detailed Description


_TC Synchronization and Channel Coding_, Blue Book, July 2021. These are tables and constants; the arithmetic is in `bch` and `ccsds_tm`. A transmission is the start sequence, codewords of 64 bits, and the tail (5.2). The randomizer goes on the transfer frame before coding and comes off after decoding (6.3).




**See also:** docs/design/bch.md 


**See also:** docs/design/frame-description.md for the fields and stages. 



    
## Public Attributes Documentation




### variable dp\_CCSDS\_TC\_BCH 

_The (63,56) BCH code, sent as 64 bits (3.2, 3.3)._ 
```C++
const dp_bch_code_t dp_CCSDS_TC_BCH;
```



`g(x) = x^7 + x^6 + x^2 + 1`, all seven parity bits inverted, one zero after them. 


        

<hr>



### variable dp\_CCSDS\_TC\_RAND 

_The randomizer (6.2), for_ [_**dp\_ccsds\_tm\_randomise\_with**_](ccsds__tm_8h.md#function-dp_ccsds_tm_randomise_with) _._
```C++
const dp_ccsds_tm_rand_t dp_CCSDS_TC_RAND;
```



`h(x) = x^8 + x^6 + x^4 + x^3 + x^2 + x + 1`, all ones at the start of the transfer frame, 255 bits long. Neither of the downlink's two randomizers makes this sequence. 


        

<hr>
## Public Functions Documentation




### function dp\_ccsds\_tc\_frame\_describe 

_Describe one coded uplink transmission._ 
```C++
int dp_ccsds_tc_frame_describe (
    size_t frame_len,
    const uint8_t * frame_bits,
    dp_wfm_frame_desc_t * out
) 
```



Six fields, in the order they are sent: `start`, `frame`, `fecf` (the CRC), `fill` (0, 1, 0, 1... up to a whole codeword; absent when none is needed), `check` (the code's bits) and `tail`. Three stages, in the order they run:



|stage   |covers    |
|-----|-----|
|DP\_WFM\_STAGE\_CRC16   |`frame`..`fecf`    |
|DP\_WFM\_STAGE\_RANDOMISE   |`frame`..`fecf`    |
|DP\_WFM\_STAGE\_BCH   |`frame`..`check`   |






The start sequence and the tail are in no cover: they are what a receiver looks for. On the wire the BCH stage's fields are codewords of 64 bits, and the frame's header is in the first one as it is.




**Parameters:**


* `frame_len` The transfer frame in octets, without its CRC: 1 to 1,022. 
* `frame_bits` Its bits, one per byte, borrowed for as long as `out` is used. NULL makes `frame` a data field, whose bits come with each [**dp\_wfm\_frame\_assemble\_data**](wfm__frame_8h.md#function-dp_wfm_frame_assemble_data). 
* `out` Receives the description. 



**Returns:**

0, or -1 for a length outside the range.



```C++
dp_wfm_frame_desc_t d;
dp_wfm_frame_ops_t  ops;
dp_wfm_frame_rx_t   rx;
uint8_t             frame[80] = { 1, 0, 1 }, sent[208];
dp_ccsds_tc_frame_ops (&ops, 1);
if (dp_ccsds_tc_frame_describe (10, frame, &d) != 0
    || dp_wfm_frame_assemble (&d, &ops, sent, 208) != 208)
  return 1;
sent[20] ^= 1u; // one bit wrong in the first codeword
if (dp_wfm_frame_check (&d, &ops, sent, &rx) != 1
    || rx.stage[2].corrected != 1 || memcmp (sent + 16, frame, 80) != 0)
  return 1;
```
 


        

<hr>



### function dp\_ccsds\_tc\_frame\_ops 

_The kernels a described CCSDS frame is made and read with._ 
```C++
void dp_ccsds_tc_frame_ops (
    dp_wfm_frame_ops_t * out,
    int correct
) 
```



The uplink's own and [**dp\_ccsds\_tm\_frame\_ops**](ccsds__tm__frame_8h.md#function-dp_ccsds_tm_frame_ops)'s, so one table does for a frame of either link:



* `DP_WFM_STAGE_RANDOMISE` with [**DP\_CCSDS\_TC\_RAND\_DEPTH**](ccsds__tc_8h.md#define-dp_ccsds_tc_rand_depth) as its `depth` is [**dp\_CCSDS\_TC\_RAND**](ccsds__tc_8h.md#variable-dp_ccsds_tc_rand). The downlink's keep their numbers.
* `DP_WFM_STAGE_BCH` covers the information and, as its last field, a derived one for the check bits, 8 for every 56 before it. A cover that is not whole codewords is refused, and so is a stage with a `depth` or a `unit_bits`: it has one code and does not interleave.
* The outer and the inner code are the downlink's. Each frame starts the inner code from zero.




[**dp\_wfm\_frame\_check**](wfm__frame_8h.md#function-dp_wfm_frame_check) decodes the codewords and puts the information back together where the description has it, with zeros in the check field. Each codeword is a unit: `ok` counts those not refused, `corrected` and `symbols` those with a bit corrected, and `leading` those good before the first refused one. A refused codeword's bits stay as received, and the others are corrected and in place all the same. So a frame's header can be read as soon as `leading` is 1, whatever came after it.




**Parameters:**


* `out` Receives the table. 
* `correct` Non-zero corrects one error in a BCH codeword, zero only detects. It is the receiver's choice, and nothing in the frame says it. 




        

<hr>
## Macro Definition Documentation





### define DP\_CCSDS\_TC\_FRAME\_MAX 

_Octets in the longest transfer frame, the CRC's two included: its length field has 10 bits._ 
```C++
#define DP_CCSDS_TC_FRAME_MAX `1024u`
```




<hr>



### define DP\_CCSDS\_TC\_RAND\_DEPTH 

_The_ `depth` _of a_`DP_WFM_STAGE_RANDOMISE` _that names_[_**dp\_CCSDS\_TC\_RAND**_](ccsds__tc_8h.md#variable-dp_ccsds_tc_rand) _. 0 to 2 are the downlink's (_[_**dp\_ccsds\_tm\_rand\_select**_](ccsds__tm_8h.md#function-dp_ccsds_tm_rand_select) _)._
```C++
#define DP_CCSDS_TC_RAND_DEPTH `3u`
```




<hr>



### define DP\_CCSDS\_TC\_START\_BITS 

_Bits in_ [_**DP\_CCSDS\_TC\_START\_SEQ**_](ccsds__tc_8h.md#define-dp_ccsds_tc_start_seq) _._
```C++
#define DP_CCSDS_TC_START_BITS `16u`
```




<hr>



### define DP\_CCSDS\_TC\_START\_SEQ 

_The start sequence with BCH, sent from its most significant bit (5.2.2.2). It is not coded._ 
```C++
#define DP_CCSDS_TC_START_SEQ `0xEB90u`
```




<hr>



### define DP\_CCSDS\_TC\_TAIL\_BITS 

_Bits in_ [_**DP\_CCSDS\_TC\_TAIL\_SEQ**_](ccsds__tc_8h.md#define-dp_ccsds_tc_tail_seq) _._
```C++
#define DP_CCSDS_TC_TAIL_BITS `64u`
```




<hr>



### define DP\_CCSDS\_TC\_TAIL\_SEQ 

_The tail sequence with BCH, sent from its most significant bit (5.2.4.1)._ 
```C++
#define DP_CCSDS_TC_TAIL_SEQ `UINT64_C (0xC5C5C5C5C5C5C579)`
```



As sent, [**dp\_CCSDS\_TC\_BCH**](ccsds__tc_8h.md#variable-dp_ccsds_tc_bch) refuses it in both modes. With exactly two bit errors a correcting decoder takes it for a codeword every time, so a receiver ends a frame by its length and lets the tail confirm it. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ccsds_tc/ccsds_tc.h`

