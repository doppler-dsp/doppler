

# File bpsk\_only\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dsss\_receiver**](dir_6f60e61f873068f58aa42ec05bfb1a20.md) **>** [**bpsk\_only\_private.h**](bpsk__only__private_8h.md)

[Go to the source code of this file](bpsk__only__private_8h_source.md)

_The one place the DSSS receivers say which PSK orders they take: internals, never a caller's API._ [More...](#detailed-description)

* `#include <stdio.h>`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  const char \* | [**dp\_bpsk\_only\_why**](#function-dp_bpsk_only_why) (int m) <br>_Why a DSSS receiver refuses a PSK order, or NULL when it takes it._  |


























## Detailed Description


DsssReceiver and AsyncDsssReceiver, and through it AsyncDsssPool, take BPSK only for now (doppler#4159): the carrier loop ahead of each demodulator is set up for BPSK. One copy, so all three refuse the same orders in the same words. 


    
## Public Static Functions Documentation




### function dp\_bpsk\_only\_why 

_Why a DSSS receiver refuses a PSK order, or NULL when it takes it._ 
```C++
static inline const char * dp_bpsk_only_why (
    int m
) 
```





**Parameters:**


* `m` The PSK order asked for. 



**Returns:**

NULL for 2 (BPSK); else a sentence naming `m`, valid until this thread asks again. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dsss_receiver/bpsk_only_private.h`

