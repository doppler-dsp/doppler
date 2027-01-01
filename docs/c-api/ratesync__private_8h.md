

# File ratesync\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**ratesync**](dir_6debd7d9ad90888bb5b8a40a122d95e8.md) **>** [**ratesync\_private.h**](ratesync__private_8h.md)

[Go to the source code of this file](ratesync__private_8h_source.md)

_Where the terminal stage's next output reads the input._ [More...](#detailed-description)

* `#include "doppler/ratesync/ratesync_core.h"`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_ratesync\_acquire\_block**](#function-dp_ratesync_acquire_block) ([**dp\_timing\_est\_state\_t**](structdp__timing__est__state__t.md) \* est, size\_t symbols, double quality, int \* run, uint64\_t \* origin, uint64\_t index, float \_Complex x, double \* eye) <br>_One input to a feedforward acquisition's block, and the eye when a block passes._  |
|  int | [**dp\_ratesync\_loop\_seed\_eye**](#function-dp_ratesync_loop_seed_eye) ([**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md) \* l, double decim, double t\_next, double eye, double rate, int set\_rate) <br>_Seed the loop from an eye center on the owner's input timeline._  |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  double | [**dp\_ratesync\_loop\_next\_read**](#function-dp_ratesync_loop_next_read) (const [**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md) \* l, double decim, uint64\_t term\_in, double delay) <br>_The input instant, on the owner's input timeline, that the terminal stage's next output reads._  |
|  size\_t | [**dp\_ratesync\_loop\_outputs\_to\_strobe**](#function-dp_ratesync_loop_outputs_to_strobe) (const [**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md) \* l) <br>_The outputs until the next one that can move the loop's control or make a symbol, that one included._  |
|  double | [**dp\_ratesync\_next\_read**](#function-dp_ratesync_next_read) (const [**dp\_ratesync\_state\_t**](structdp__ratesync__state__t.md) \* s) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_RATESYNC\_SETTLE\_JITTER**](ratesync__private_8h.md#define-dp_ratesync_settle_jitter)  `0.29`<br> |
| define  | [**DP\_RATESYNC\_SETTLE\_OPEN**](ratesync__private_8h.md#define-dp_ratesync_settle_open)  `0.73`<br> |
| define  | [**DP\_RATESYNC\_SETTLE\_SCATTER**](ratesync__private_8h.md#define-dp_ratesync_settle_scatter)  `0.036`<br> |
| define  | [**DP\_RATESYNC\_SETTLE\_SHIFT**](ratesync__private_8h.md#define-dp_ratesync_settle_shift)  `0.32`<br> |

## Detailed Description


Not part of the public API. [**dp\_ratesync\_seed()**](ratesync__core_8h.md#function-dp_ratesync_seed) places an output by this mapping, and the harnesses that measure an output's timing error read it back (native/tests/ratesync/ratesync\_settle\_test.h), so there is one statement of it and a change to it moves both.


The estimator seed's loop-level pieces live here too: the eye-to-seed conversion and the acquisition's block, which every owner of the shared loop (RateSync, MpskReceiver) runs by the same code. No caller outside the library needs them; a `_private.h` is not exported, and an owner in another module reaches it through the static archive, as async\_dsss\_pool reaches [**async\_dsss\_receiver\_private.h**](async__dsss__receiver__private_8h.md). 


    
## Public Functions Documentation




### function dp\_ratesync\_acquire\_block 

_One input to a feedforward acquisition's block, and the eye when a block passes._ 
```C++
int dp_ratesync_acquire_block (
    dp_timing_est_state_t * est,
    size_t symbols,
    double quality,
    int * run,
    uint64_t * origin,
    uint64_t index,
    float _Complex x,
    double * eye
) 
```



The block logic every owner of the loop runs while it acquires: the first input of an acquisition (`*run` 0) resets the estimator and marks its index as the block's origin, so the estimate's `eye` counts from there; a block of `symbols` symbols (at the estimator's DP\_TIMING\_EST\_MATCHED\_SPS) is closed, and one whose quality is at or above `quality` returns its eye on the owner's timeline. A block that does not pass is dropped and the next one starts on the next input. Seeding from the eye ([**dp\_ratesync\_loop\_seed\_eye()**](ratesync__private_8h.md#function-dp_ratesync_loop_seed_eye)) ends the acquisition, and the owner clears `*run` then.




**Parameters:**


* `est` A matched estimator ([**dp\_timing\_est\_create\_matched()**](timing__est__core_8h.md#function-dp_timing_est_create_matched)). 
* `symbols` Symbols a block estimates over, &gt; 0. 
* `quality` The pass figure, in (0, 1). 
* `run` The owner's acquisition flag, kept in its state. 
* `origin` The owner's block origin, kept in its state. 
* `index` This input's index on the owner's timeline. 
* `x` The input. 
* `eye` Receives the eye when the return is 1. 



**Returns:**

1 when this input closed a block that passed, else 0. 





        

<hr>



### function dp\_ratesync\_loop\_seed\_eye 

_Seed the loop from an eye center on the owner's input timeline._ 
```C++
int dp_ratesync_loop_seed_eye (
    dp_ratesync_loop_t * l,
    double decim,
    double t_next,
    double eye,
    double rate,
    int set_rate
) 
```



The one conversion from an eye (an instant where a symbol is to be read; any whole number of symbols either side will do, past or future) to [**dp\_ratesync\_loop\_seed()**](ratesync__core_8h.md#function-dp_ratesync_loop_seed)'s `ahead`: the distance from the next output's read instant `t_next` (dp\_ratesync\_loop\_next\_read()) to the next eye at or after it, wrapped into one symbol, in output periods at the rate the loop will hold, `decim / (R (1 + integ))` inputs each.




**Parameters:**


* `l` A loop bound to its cascade. 
* `decim` The owner's inputs to one terminal-stage input. 
* `t_next` dp\_ratesync\_loop\_next\_read() now. 
* `eye` An eye center, in the owner's inputs. 
* `rate` As [**dp\_ratesync\_loop\_seed()**](ratesync__core_8h.md#function-dp_ratesync_loop_seed). 
* `set_rate` As [**dp\_ratesync\_loop\_seed()**](ratesync__core_8h.md#function-dp_ratesync_loop_seed). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID with nothing changed: a non-finite `eye`, a loop with no cascade bound, a `rate` out of range. 





        

<hr>
## Public Static Functions Documentation




### function dp\_ratesync\_loop\_next\_read 

_The input instant, on the owner's input timeline, that the terminal stage's next output reads._ 
```C++
static inline double dp_ratesync_loop_next_read (
    const dp_ratesync_loop_t * l,
    double decim,
    uint64_t term_in,
    double delay
) 
```



The inputs the stage has been handed (`term_in`) and its accumulator's lead ([**dp\_resamp\_get\_ctrl\_lead()**](resamp__core_8h.md#function-dp_resamp_get_ctrl_lead)) say where on the stage's own timeline; `decim`, the owner's inputs to one terminal-stage input, scales that to the owner's inputs; the cascade's group delay (`delay`, in those inputs, [**dp\_RateConverter\_get\_group\_delay()**](RateConverter__core_8h.md#function-dp_rateconverter_get_group_delay)) is what an output lags its input by. Unsteered it is `outputs / rate - delay`; steered, the count of outputs no longer says and the accumulator still does. Every owner of the loop places a seed by this one statement (RateSync's dp\_ratesync\_next\_read() is it on RateSync's fields).




**Parameters:**


* `l` A loop bound to its cascade (`term` non-NULL). 
* `decim` The owner's inputs to one terminal-stage input. 
* `term_in` Inputs the terminal stage has been handed. 
* `delay` The cascade's group delay, in the owner's inputs. 



**Returns:**

The instant, in the owner's inputs since its create or reset. 





        

<hr>



### function dp\_ratesync\_loop\_outputs\_to\_strobe 

_The outputs until the next one that can move the loop's control or make a symbol, that one included._ 
```C++
static inline size_t dp_ratesync_loop_outputs_to_strobe (
    const dp_ratesync_loop_t * l
) 
```



Both happen on a strobe, every m-th output once the cascade has filled; a seed ends on an output of its own.




**Parameters:**


* `l` Must be non-NULL. 



**Returns:**

The count, 1 or more. 





        

<hr>



### function dp\_ratesync\_next\_read 

```C++
static inline double dp_ratesync_next_read (
    const dp_ratesync_state_t * s
) 
```




<hr>
## Macro Definition Documentation





### define DP\_RATESYNC\_SETTLE\_JITTER 

```C++
#define DP_RATESYNC_SETTLE_JITTER `0.29`
```



The strobe's error squared is this times bn, where it decides a slip. 


        

<hr>



### define DP\_RATESYNC\_SETTLE\_OPEN 

```C++
#define DP_RATESYNC_SETTLE_OPEN `0.73`
```



Rate over bn times this is how far off the loop's rate already put it. 


        

<hr>



### define DP\_RATESYNC\_SETTLE\_SCATTER 

```C++
#define DP_RATESYNC_SETTLE_SCATTER `0.036`
```



The rms scatter about that. 


        

<hr>



### define DP\_RATESYNC\_SETTLE\_SHIFT 

```C++
#define DP_RATESYNC_SETTLE_SHIFT `0.32`
```



Rate over bn times this is how much nearer the slip point a rate brings. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ratesync/ratesync_private.h`

