

# File hbdecim\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim**](dir_29792a392a590bbead7fbef545faea73.md) **>** [**hbdecim\_private.h**](hbdecim__private_8h.md)

[Go to the source code of this file](hbdecim__private_8h_source.md)

_What the two half-band decimators share, written once._ [More...](#detailed-description)

* `#include "doppler/dp_one_body_private.h"`
* `#include "doppler/hbdecim/hbdecim_r2c_core.h"`
* `#include <stddef.h>`
* `#include <string.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_\_hbdecim\_r2c\_holds**](#function-dp__hbdecim_r2c_holds) (const [**dp\_hbdecim\_r2c\_state\_t**](hbdecim__r2c__core_8h.md#typedef-dp_hbdecim_r2c_state_t) \* r) <br>_Whether the real-input decimator holds a sample._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_HB\_EXECUTE**](hbdecim__private_8h.md#define-dp_hb_execute) (pfx, STATE\_T, IN\_T, OUTPUT\_AT, AFTER) <br>_See the file's comment._  |

## Detailed Description


hbdecim\_core.c filters complex samples and hbdecim\_r2c\_core.c real ones. Each keeps its even and its odd input samples in a ring of its own, stored twice so that any window is one piece of memory, newest sample first. What they compute from the two windows differs; how samples get there does not.


DP\_HB\_EXECUTE (pfx, STATE\_T, IN\_T, OUTPUT\_AT, AFTER) defines, for a state with even\_buf, odd\_buf, even\_head, odd\_head, even\_cap, even\_mask, num\_taps, has\_pending, pending and consumed, the whole of execute():  `OUTPUT_AT (r, e, o, i)` is the caller's filter: output `i` of a run, from the newest even sample at `e` and the newest odd one at `o`. `AFTER (r, n)` follows a run of `n` outputs.


The plain way is the rings, a pair at a time: push it, filter it. A vector load then reads back a store narrower than itself, which a processor cannot forward and waits for (doppler#4295). On x86-64, where that wait is long, the windows come from one of three places, by the pairs a call brings:



* up to DP\_HB\_STEP\_MAX, the plain way;
* then the rings, several pairs pushed and then filtered together. A filter shorter than its ring leaves room for that: 14 pairs for 19 taps in a ring of 32;
* from DP\_HB\_RUN\_MIN on, a block on the stack, which has no such load.




Elsewhere the plain way is the only one. A Snapdragon X2 waits little: a block saved a long call 6 to 17 % with clang, and choosing it cost MpskReceiver, whose real half-band at 4 samples a symbol runs 2 pairs a call, up to 14 %. 


    
## Public Functions Documentation




### function dp\_\_hbdecim\_r2c\_holds 

_Whether the real-input decimator holds a sample._ 
```C++
int dp__hbdecim_r2c_holds (
    const dp_hbdecim_r2c_state_t * r
) 
```





**Parameters:**


* `r` Must be non-NULL. 



**Returns:**

1 when an input sample waits for its partner, else 0. 





        

<hr>
## Macro Definition Documentation





### define DP\_HB\_EXECUTE 

_See the file's comment._ 
```C++
#define DP_HB_EXECUTE (
    pfx,
    STATE_T,
    IN_T,
    OUTPUT_AT,
    AFTER
) 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/hbdecim/hbdecim_private.h`

