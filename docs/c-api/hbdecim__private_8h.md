

# File hbdecim\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim**](dir_29792a392a590bbead7fbef545faea73.md) **>** [**hbdecim\_private.h**](hbdecim__private_8h.md)

[Go to the source code of this file](hbdecim__private_8h_source.md)

_The delay lines of the two half-band decimators, written once._ [More...](#detailed-description)

* `#include "doppler/hbdecim/hbdecim_r2c_core.h"`
* `#include <stddef.h>`
* `#include <string.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_\_hbdecim\_r2c\_holds**](#function-dp__hbdecim_r2c_holds) (const [**dp\_hbdecim\_r2c\_state\_t**](hbdecim__r2c__core_8h.md#typedef-dp_hbdecim_r2c_state_t) \* r) <br>_1 when the real-input decimator holds an input sample that waits for its partner, else 0._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_HB\_BLOCK**](hbdecim__private_8h.md#define-dp_hb_block)  `128u`<br>_Pairs laid out per block._  |
| define  | [**DP\_HB\_DELAY\_LINES**](hbdecim__private_8h.md#define-dp_hb_delay_lines) (pfx, STATE\_T, IN\_T, OUT\_RUN) <br>_See the file's comment._  |
| define  | [**DP\_HB\_RUN\_MIN**](hbdecim__private_8h.md#define-dp_hb_run_min)  `128u`<br>_The fewest pairs worth a block: where its copies cost less than the waits they save. validate\_resample\_call\_length, 19 to 128 taps, gcc and clang: about 8 pairs on Zen 5, and 64 to 128 on a Snapdragon X2, which waits little._  |
| define  | [**DP\_HB\_TAPS\_MAX**](hbdecim__private_8h.md#define-dp_hb_taps_max)  `128u`<br>_The longest filter that goes by blocks: a block copies as much._  |

## Detailed Description


hbdecim\_core.c filters complex samples and hbdecim\_r2c\_core.c real ones. Each keeps its even and its odd input samples in a ring of its own, stored twice so that any window is one piece of memory, newest sample first. What they compute from the two windows differs; how samples get there does not.


DP\_HB\_DELAY\_LINES (pfx, STATE\_T, IN\_T, OUT\_RUN) defines, for a state with even\_buf, odd\_buf, even\_head, odd\_head, even\_cap, even\_mask and num\_taps:  `OUT_RUN (r, e, o, c, out)` is the caller's filter: `c` outputs, where output i has its newest samples at `e + c - 1 - i` and `o + c - 1 - i`. Every output goes through that one function, so give it DP\_ONE\_BODY: a long call and short ones then agree to the bit.


The windows come from one of two places:



* the rings. A filter shorter than its ring leaves room to push several pairs and filter them together: 14 for 19 taps in a ring of 32;
* a block on the stack, from DP\_HB\_RUN\_MIN pairs up. A push and then a vector load read back a store narrower than the load, which a processor cannot forward and waits for (doppler#4295). A block has no such load.




Input is read before the outputs it may share memory with are written, so `out` may be `in`. 


    
## Public Functions Documentation




### function dp\_\_hbdecim\_r2c\_holds 

_1 when the real-input decimator holds an input sample that waits for its partner, else 0._ 
```C++
int dp__hbdecim_r2c_holds (
    const dp_hbdecim_r2c_state_t * r
) 
```




<hr>
## Macro Definition Documentation





### define DP\_HB\_BLOCK 

_Pairs laid out per block._ 
```C++
#define DP_HB_BLOCK `128u`
```




<hr>



### define DP\_HB\_DELAY\_LINES 

_See the file's comment._ 
```C++
#define DP_HB_DELAY_LINES (
    pfx,
    STATE_T,
    IN_T,
    OUT_RUN
) 
```




<hr>



### define DP\_HB\_RUN\_MIN 

_The fewest pairs worth a block: where its copies cost less than the waits they save. validate\_resample\_call\_length, 19 to 128 taps, gcc and clang: about 8 pairs on Zen 5, and 64 to 128 on a Snapdragon X2, which waits little._ 
```C++
#define DP_HB_RUN_MIN `128u`
```




<hr>



### define DP\_HB\_TAPS\_MAX 

_The longest filter that goes by blocks: a block copies as much._ 
```C++
#define DP_HB_TAPS_MAX `128u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/hbdecim/hbdecim_private.h`

