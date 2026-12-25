

# File dp\_crc16.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_crc16.h**](dp__crc16_8h.md)

[Go to the source code of this file](dp__crc16_8h_source.md)

_CRC-16-CCITT over a bit stream — the one CRC shared by every doppler frame producer and consumer._ [More...](#detailed-description)

* `#include "doppler/dp_crc.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  uint16\_t | [**dp\_crc16\_ccitt**](#function-dp_crc16_ccitt) (const uint8\_t \* bits, size\_t n) <br>_CRC-16-CCITT (poly 0x1021, init 0xFFFF) over a bit stream, MSB-first._  |


























## Detailed Description


The DSSS burst frame convention is `sync | payload | CRC-16`, with the 16-bit trailer computed over the payload bits only and transmitted MSB-first. `burst_demod` validates it on receive and a frame's CRC stage (`DP_WFM_STAGE_CRC16`, `wfm/wfm_frame.h`) appends it on transmit; both call this one inline so the two ends can never drift.


Header-only (like `dp_wfm_synth_mls_poly`) so no component grows a link-line dependency for a 10-line kernel. It is one row of the parametric CRC in `dp_crc.h` (CRC-16/IBM-3740, the catalogue's name for this model), not a second implementation of the arithmetic. 


    
## Public Static Functions Documentation




### function dp\_crc16\_ccitt 

_CRC-16-CCITT (poly 0x1021, init 0xFFFF) over a bit stream, MSB-first._ 
```C++
static inline uint16_t dp_crc16_ccitt (
    const uint8_t * bits,
    size_t n
) 
```



Each input byte carries ONE bit (0/1) in its LSB — the natural form for the unpacked bit arrays doppler's frame paths pass around, not a packed byte-stream CRC.




**Parameters:**


* `bits` Array of `n` bytes, each 0 or 1 (only the LSB is used). 
* `n` Number of bits. 



**Returns:**

The 16-bit CRC; transmit it MSB-first (`(crc >> 15) & 1` goes first on the wire). 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_crc16.h`

