

# File lock\_combine\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**lock\_combine**](dir_00955f980660f6ddfa5a8ef24837864d.md) **>** [**lock\_combine\_core.h**](lock__combine__core_8h.md)

[Go to the source code of this file](lock__combine__core_8h_source.md)

_One lock answer from several lock flags, sized from one budget._ [More...](#detailed-description)

* `#include "doppler/lockdet/lockdet_core.h"`
* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_lock\_budget\_t**](structdp__lock__budget__t.md) <br>_What the caller will accept. A field of 0 takes its default, so_ `{ .drop = 1e-4 }` _changes one thing._ |
| struct | [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) <br>_One flag, and what turns its samples into seconds._  |
| struct | [**dp\_lock\_report\_t**](structdp__lock__report__t.md) <br>_What a set of counts gives, for one flag or for several._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_lock\_combine**](#function-dp_lock_combine) (const [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) \* flags, size\_t n, uint64\_t \* down) <br>_Is everything locked, now._  |
|  [**dp\_lock\_report\_t**](structdp__lock__report__t.md) | [**dp\_lock\_combine\_report**](#function-dp_lock_combine_report) (const [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) \* flags, size\_t n, double span) <br>_What the counts in use give, changing nothing._  |
|  [**dp\_lock\_report\_t**](structdp__lock__report__t.md) | [**dp\_lock\_combine\_size**](#function-dp_lock_combine_size) (const [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) \* flags, size\_t n, const [**dp\_lock\_budget\_t**](structdp__lock__budget__t.md) \* budget) <br>_Choose every flag's verify counts, and say what they give._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_LOCK\_COMBINE\_DECLARE**](lock__combine__core_8h.md#define-dp_lock_combine_declare)  `1e-2`<br>_Default chance that any ONE flag declares in the span, on noise._  |
| define  | [**DP\_LOCK\_COMBINE\_DROP**](lock__combine__core_8h.md#define-dp_lock_combine_drop)  `1e-3`<br>_Default chance that the answer drops in the span, signal good._  |
| define  | [**DP\_LOCK\_COMBINE\_MAX**](lock__combine__core_8h.md#define-dp_lock_combine_max)  `64u`<br>_The most flags one answer takes: one bit each in_ `down` _._ |
| define  | [**DP\_LOCK\_COMBINE\_SPAN**](lock__combine__core_8h.md#define-dp_lock_combine_span)  `600.0`<br>_Default span the chances are over, in seconds._  |

## Detailed Description


A receiver has several lock flags and its caller wants one answer: is everything locked. [**dp\_lock\_combine()**](lock__combine__core_8h.md#function-dp_lock_combine) gives it. [**dp\_lock\_combine\_size()**](lock__combine__core_8h.md#function-dp_lock_combine_size) chooses every flag's verify counts, so that the answer holds on a good signal and no flag declares on noise, over a stated span of time.


There is no object here. Sizing writes the counts into the caller's own detectors, and the answer is a function of them, so nothing is owned, nothing is destroyed and nothing needs saving.


Why the sizing is what it is: docs/design/lock-combine.md.


Example  a code flag and a timing flag, checked every 4000 and 30000 samples at 1 MHz: 
```C++
#include "doppler/lock_combine/lock_combine_core.h"
#include <assert.h>

int main (void)
{
  dp_lockdet_state_t *code   = dp_lockdet_create (3.0, 3.0, 1, 1);
  dp_lockdet_state_t *timing = dp_lockdet_create (0.3, 0.3, 1, 1);
  dp_lockdet_set_rates (code, 4000, 0.01, 1e-3);
  dp_lockdet_set_rates (timing, 30000, 0.01, 1e-3);

  dp_lock_flag_t flags[] = { { code, 1e6 }, { timing, 1e6 } };
  dp_lock_report_t r     = dp_lock_combine_size (flags, 2, NULL);
  assert (r.status == DP_OK);
  assert (r.drop_chance <= 1e-3);  // over 600 s of good signal
  assert (r.loss_time < 0.03);     // seconds to report a lost signal

  uint64_t down;
  assert (!dp_lock_combine (flags, 2, &down));
  assert (down == 3);              // both flags are down

  dp_lockdet_destroy (code);
  dp_lockdet_destroy (timing);
  return 0;
}
```
 


    
## Public Functions Documentation




### function dp\_lock\_combine 

_Is everything locked, now._ 
```C++
int dp_lock_combine (
    const dp_lock_flag_t * flags,
    size_t n,
    uint64_t * down
) 
```



It needs no sizing first, only the detectors' current decisions.




**Parameters:**


* `flags` The flags; at most DP\_LOCK\_COMBINE\_MAX of them. 
* `n` How many. 
* `down` Written when not NULL: bit i is set when flag i is down. 



**Returns:**

1 when there is at least one flag and all are locked, else 0. More than DP\_LOCK\_COMBINE\_MAX flags read 0 with every bit set. 





        

<hr>



### function dp\_lock\_combine\_report 

_What the counts in use give, changing nothing._ 
```C++
dp_lock_report_t dp_lock_combine_report (
    const dp_lock_flag_t * flags,
    size_t n,
    double span
) 
```





**Parameters:**


* `flags` The flags; 1 to DP\_LOCK\_COMBINE\_MAX of them. 
* `n` How many; 1 reads one flag on its own. 
* `span` Seconds the chances are over; 0 for the default. 



**Returns:**

The report. Refuses what [**dp\_lock\_combine\_size()**](lock__combine__core_8h.md#function-dp_lock_combine_size) refuses, but for the budget, which it does not have. 





        

<hr>



### function dp\_lock\_combine\_size 

_Choose every flag's verify counts, and say what they give._ 
```C++
dp_lock_report_t dp_lock_combine_size (
    const dp_lock_flag_t * flags,
    size_t n,
    const dp_lock_budget_t * budget
) 
```



Call it once, after the detectors have been created and have stated their rates ([**dp\_lockdet\_set\_rates()**](lockdet__core_8h.md#function-dp_lockdet_set_rates)); again if any of them changes. It writes `n_up` and `n_down` and keeps thresholds, rates and the current decision.


Nothing is written unless every flag can be sized. A flag is refused, and `bad` names it, when its detector is NULL, its `rate` is not a positive number, it has not stated its rates, or its checks are wrong so often that no count meets the budget.




**Parameters:**


* `flags` The flags; 1 to DP\_LOCK\_COMBINE\_MAX of them. 
* `n` How many. 
* `budget` What to accept; NULL for the defaults. 



**Returns:**

The report, for the answer. [**dp\_lock\_combine\_report()**](lock__combine__core_8h.md#function-dp_lock_combine_report) on a single flag gives that flag's. 





        

<hr>
## Macro Definition Documentation





### define DP\_LOCK\_COMBINE\_DECLARE 

_Default chance that any ONE flag declares in the span, on noise._ 
```C++
#define DP_LOCK_COMBINE_DECLARE `1e-2`
```




<hr>



### define DP\_LOCK\_COMBINE\_DROP 

_Default chance that the answer drops in the span, signal good._ 
```C++
#define DP_LOCK_COMBINE_DROP `1e-3`
```




<hr>



### define DP\_LOCK\_COMBINE\_MAX 

_The most flags one answer takes: one bit each in_ `down` _._
```C++
#define DP_LOCK_COMBINE_MAX `64u`
```




<hr>



### define DP\_LOCK\_COMBINE\_SPAN 

_Default span the chances are over, in seconds._ 
```C++
#define DP_LOCK_COMBINE_SPAN `600.0`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lock_combine/lock_combine_core.h`

