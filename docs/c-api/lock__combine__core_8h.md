

# File lock\_combine\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**lock\_combine**](dir_00955f980660f6ddfa5a8ef24837864d.md) **>** [**lock\_combine\_core.h**](lock__combine__core_8h.md)

[Go to the source code of this file](lock__combine__core_8h_source.md)

_One lock answer from several lock flags, sized from one budget._ [More...](#detailed-description)

* `#include "doppler/lockdet/lockdet_core.h"`
* `#include <stdbool.h>`
* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/detection/detection_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_lock\_budget\_t**](structdp__lock__budget__t.md) <br>_What the caller will accept. A field of 0 takes its default, so_ `{ .drop = 1e-4 }` _changes one thing._ |
| struct | [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) <br>_The flags one answer is made of._  |
| struct | [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) <br>_One flag, and what turns its samples into seconds._  |
| struct | [**dp\_lock\_report\_t**](structdp__lock__report__t.md) <br>_What a set of counts gives, for one flag or for several._  |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_lock\_combine**](#function-dp_lock_combine) (const [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) \* flags, size\_t n, uint64\_t \* down) <br>_Is everything locked, now._  |
|  [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* | [**dp\_lock\_combine\_create**](#function-dp_lock_combine_create) (void) <br>_One lock answer from several lock flags._  |
|  void | [**dp\_lock\_combine\_destroy**](#function-dp_lock_combine_destroy) ([**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state) <br>_Free a combiner; the detectors are the caller's and stay._  |
|  uint64\_t | [**dp\_lock\_combine\_get\_down**](#function-dp_lock_combine_get_down) (const [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state) <br>_Which watched flags are down: bit i for flag i, in the order watch() took them. 0 when none is._  |
|  bool | [**dp\_lock\_combine\_get\_locked**](#function-dp_lock_combine_get_locked) (const [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state) <br>_Is every watched flag locked, now. False while none is watched._  |
|  [**dp\_lock\_report\_t**](structdp__lock__report__t.md) | [**dp\_lock\_combine\_report**](#function-dp_lock_combine_report) (const [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) \* flags, size\_t n, double span) <br>_What the counts in use give, changing nothing._  |
|  [**dp\_lock\_report\_t**](structdp__lock__report__t.md) | [**dp\_lock\_combine\_size**](#function-dp_lock_combine_size) (const [**dp\_lock\_flag\_t**](structdp__lock__flag__t.md) \* flags, size\_t n, const [**dp\_lock\_budget\_t**](structdp__lock__budget__t.md) \* budget) <br>_Choose every flag's verify counts, and say what they give._  |
|  int | [**dp\_lock\_combine\_watch**](#function-dp_lock_combine_watch) ([**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* a, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* b, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* c, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* d, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* e, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* f, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* g, [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) \* h, const char \*\* why) <br>_Choose the flags the answer is made of, replacing any before._  |
|  int | [**dp\_lock\_combine\_watch\_rates**](#function-dp_lock_combine_watch_rates) ([**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state, size\_t flag, double interval, double p\_miss, double p\_false, const char \*\* why) <br>_State how often one watched flag checks, and how often a check is wrong._  |
|  [**dp\_lock\_report\_t**](structdp__lock__report__t.md) | [**dp\_lock\_combine\_watch\_report**](#function-dp_lock_combine_watch_report) (const [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state) <br>_What the watched flags' counts give, over the span last sized for._  |
|  int | [**dp\_lock\_combine\_watch\_size**](#function-dp_lock_combine_watch_size) ([**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) \* state, const double \* rates, size\_t n\_rates, double span, double drop, double declare, const char \*\* why) <br>_Choose every watched flag's verify counts, so the answer keeps a promise._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_LOCK\_COMBINE\_DECLARE**](lock__combine__core_8h.md#define-dp_lock_combine_declare)  `1e-2`<br>_Default chance that any ONE flag declares in the span, on noise._  |
| define  | [**DP\_LOCK\_COMBINE\_DROP**](lock__combine__core_8h.md#define-dp_lock_combine_drop)  `1e-3`<br>_Default chance that the answer drops in the span, signal good._  |
| define  | [**DP\_LOCK\_COMBINE\_MAX**](lock__combine__core_8h.md#define-dp_lock_combine_max)  `64u`<br>_The most flags one answer takes: one bit each in_ `down` _._ |
| define  | [**DP\_LOCK\_COMBINE\_SPAN**](lock__combine__core_8h.md#define-dp_lock_combine_span)  `600.0`<br>_Default span the chances are over, in seconds._  |
| define  | [**DP\_LOCK\_COMBINE\_WATCH\_MAX**](lock__combine__core_8h.md#define-dp_lock_combine_watch_max)  `8u`<br>_The most flags one_ [_**dp\_lock\_combine\_state\_t**_](structdp__lock__combine__state__t.md) _watches._ |

## Detailed Description


A receiver has several lock flags and its caller wants one answer: is everything locked. [**dp\_lock\_combine()**](lock__combine__core_8h.md#function-dp_lock_combine) gives it. [**dp\_lock\_combine\_size()**](lock__combine__core_8h.md#function-dp_lock_combine_size) chooses every flag's verify counts, so that the answer holds on a good signal and no flag declares on noise, over a stated span of time.


Those two take the caller's own array of flags. Sizing writes the counts into the caller's detectors, and the answer is a function of them, so nothing is owned, nothing is destroyed and nothing needs saving. [**dp\_lock\_combine\_state\_t**](structdp__lock__combine__state__t.md) is that array kept for a caller who has nowhere to keep it: it is what Python's LockCombine holds.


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



It needs no sizing first, only the detectors' current decisions. Every flag must have a detector: unlike the sizing, this does not check, because it is read once a symbol.




**Parameters:**


* `flags` The flags; at most DP\_LOCK\_COMBINE\_MAX of them. 
* `n` How many. 
* `down` Written when not NULL: bit i is set when flag i is down. 



**Returns:**

1 when there is at least one flag and all are locked, else 0. More than DP\_LOCK\_COMBINE\_MAX flags read 0 with every bit set. 





        

<hr>



### function dp\_lock\_combine\_create 

_One lock answer from several lock flags._ 
```C++
dp_lock_combine_state_t * dp_lock_combine_create (
    void
) 
```



Watch the objects whose locks matter, then read `locked`. That needs no numbers. size() is for a promise about the answer: how often it may drop on a good signal, and how often a flag may declare on noise.




**Returns:**

A combiner that watches nothing and reads not locked, or NULL when out of memory. Free it with [**dp\_lock\_combine\_destroy()**](lock__combine__core_8h.md#function-dp_lock_combine_destroy).



```C++
>>> from doppler.detection import LockCombine, LockDet
>>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)
>>> lock = LockCombine()
>>> lock.watch(code, timing)
>>> code.step(5.0), lock.locked, lock.down
(1, False, 2)
>>> timing.step(0.9), lock.locked, lock.down
(1, True, 0)
```
 


        

<hr>



### function dp\_lock\_combine\_destroy 

_Free a combiner; the detectors are the caller's and stay._ 
```C++
void dp_lock_combine_destroy (
    dp_lock_combine_state_t * state
) 
```





**Parameters:**


* `state` May be NULL. 




        

<hr>



### function dp\_lock\_combine\_get\_down 

_Which watched flags are down: bit i for flag i, in the order watch() took them. 0 when none is._ 
```C++
uint64_t dp_lock_combine_get_down (
    const dp_lock_combine_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The bits. 





        

<hr>



### function dp\_lock\_combine\_get\_locked 

_Is every watched flag locked, now. False while none is watched._ 
```C++
bool dp_lock_combine_get_locked (
    const dp_lock_combine_state_t * state
) 
```





**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

True when at least one flag is watched and all are locked. 





        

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


The counts are [**dp\_det\_verify\_count()**](detection__core_8h.md#function-dp_det_verify_count)'s, one flag's chance in a span is [**dp\_det\_pfa\_cell()**](detection__core_8h.md#function-dp_det_pfa_cell)'s, and the times are [**dp\_det\_verify\_delay()**](detection__core_8h.md#function-dp_det_verify_delay)'s.


Nothing is written unless every flag can be sized. A flag is refused, and `bad` names it, when its detector is NULL, its `rate` is not a positive number, it has not stated its rates, or its checks are wrong so often that no count meets the budget.




**Parameters:**


* `flags` The flags; 1 to DP\_LOCK\_COMBINE\_MAX of them. 
* `n` How many. 
* `budget` What to accept; NULL for the defaults. 



**Returns:**

The report, for the answer. [**dp\_lock\_combine\_report()**](lock__combine__core_8h.md#function-dp_lock_combine_report) on a single flag gives that flag's. 





        

<hr>



### function dp\_lock\_combine\_watch 

_Choose the flags the answer is made of, replacing any before._ 
```C++
int dp_lock_combine_watch (
    dp_lock_combine_state_t * state,
    dp_lockdet_state_t * a,
    dp_lockdet_state_t * b,
    dp_lockdet_state_t * c,
    dp_lockdet_state_t * d,
    dp_lockdet_state_t * e,
    dp_lockdet_state_t * f,
    dp_lockdet_state_t * g,
    dp_lockdet_state_t * h,
    const char ** why
) 
```



Give a LockDet, or an object with one lock of its own: a Dll, a Costas, a CarrierNda, a SymbolSync or a RateSync. A Despreader has two, given as `code_lock` and `carrier_lock`. The objects are watched, not copied: the answer follows them.


On a refusal the flags watched before are kept.




**Parameters:**


* `state` Must be non-NULL. 
* `a` The first flag: flag 0, bit 0 of `down`. 
* `b` Flag 1. 
* `c` Flag 2. 
* `d` Flag 3. 
* `e` Flag 4. 
* `f` Flag 5. 
* `g` Flag 6. 
* `h` Flag 7. 
* `why` Receives the refusal in words, valid until the next call on `state`; may be NULL. 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID when a flag is given twice or one is left out before another.



```C++
>>> from doppler.detection import LockCombine, LockDet
>>> flag = LockDet(3.0, 3.0)
>>> LockCombine().watch(flag, flag)
Traceback (most recent call last):
    ...
ValueError: flag 1 is flag 0 again; give each flag once
```
 


        

<hr>



### function dp\_lock\_combine\_watch\_rates 

_State how often one watched flag checks, and how often a check is wrong._ 
```C++
int dp_lock_combine_watch_rates (
    dp_lock_combine_state_t * state,
    size_t flag,
    double interval,
    double p_miss,
    double p_false,
    const char ** why
) 
```



For a flag inside another object, whose detector has no set\_rates() to call. A SymbolSync has stated its own. The numbers are cleared when the object's lock rule changes, and are then stated again.


Every check must be independent of the last one, so a lock that looks at a smoothed value on every symbol has no honest numbers to give.




**Parameters:**


* `state` Must be non-NULL. 
* `flag` Which flag, from 0, in the order watch() took them. 
* `interval` Samples between checks; &gt; 0. 
* `p_miss` Chance that one check misses on a good signal; in (0, 1). 
* `p_false` Chance that one check passes on noise; in (0, 1). 
* `why` As [**dp\_lock\_combine\_watch()**](lock__combine__core_8h.md#function-dp_lock_combine_watch). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID with nothing changed.



```C++
>>> from doppler.detection import LockCombine, LockDet
>>> lock = LockCombine()
>>> lock.watch(LockDet(3.0, 3.0))
>>> lock.set_rates(0, interval=4000, p_miss=0.01, p_false=1e-3)
>>> lock.size([1e6])
>>> lock.report().drop_chance < 1e-3
True
```
 


        

<hr>



### function dp\_lock\_combine\_watch\_report 

_What the watched flags' counts give, over the span last sized for._ 
```C++
dp_lock_report_t dp_lock_combine_watch_report (
    const dp_lock_combine_state_t * state
) 
```



The drop figures count only time on a good signal, and the declare figures only time on noise. The declare figures are bounds, however the flags are related: the chance is at most `declare_chance` and the average gap at least `declare_gap`.


The two times assume level thresholds (`up_thresh` equal to `down_thresh`). With a gap between them the real times are longer.




**Parameters:**


* `state` Must be non-NULL. 



**Returns:**

The report. Every figure is NaN before a size(), and after a flag has lost its stated rates.



```C++
>>> from doppler.detection import LockCombine, LockDet
>>> code, timing = LockDet(3.0, 3.0), LockDet(0.3, 0.3)
>>> code.set_rates(4000, 0.01, 1e-3)
>>> timing.set_rates(30000, 0.01, 1e-3)
>>> lock = LockCombine()
>>> lock.watch(code, timing)
>>> lock.size([1e6])
>>> r = lock.report()
>>> r.drop_chance < 1e-3, r.loss_time < 0.03
(True, True)
```
 


        

<hr>



### function dp\_lock\_combine\_watch\_size 

_Choose every watched flag's verify counts, so the answer keeps a promise._ 
```C++
int dp_lock_combine_watch_size (
    dp_lock_combine_state_t * state,
    const double * rates,
    size_t n_rates,
    double span,
    double drop,
    double declare,
    const char ** why
) 
```



On a good signal the answer drops with chance at most `drop` in `span` seconds. On noise each flag declares with chance at most `declare` in the same time. report() says what the counts chosen give.


A flag is refused when it has not stated its rates: a guessed rate would size a count that means nothing. State them with set\_rates().




**Parameters:**


* `state` Must be non-NULL. 
* `rates` Samples a second into each flag's object, one a flag; a single one is for all of them. 
* `n_rates` How many. 
* `span` Seconds the two chances are over. 
* `drop` Chance the answer drops, on a good signal; in (0, 1). 
* `declare` Chance any one flag declares, on noise; in (0, 1). 
* `why` As [**dp\_lock\_combine\_watch()**](lock__combine__core_8h.md#function-dp_lock_combine_watch). 



**Returns:**

DP\_OK, or DP\_ERR\_INVALID with no count changed.



```C++
>>> from doppler.detection import LockCombine, LockDet
>>> lock = LockCombine()
>>> lock.watch(LockDet(3.0, 3.0))
>>> lock.size([1e6])  # doctest: +ELLIPSIS
Traceback (most recent call last):
    ...
ValueError: flag 0 has not stated how often its checks are wrong; ...
```
 


        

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



### define DP\_LOCK\_COMBINE\_WATCH\_MAX 

_The most flags one_ [_**dp\_lock\_combine\_state\_t**_](structdp__lock__combine__state__t.md) _watches._
```C++
#define DP_LOCK_COMBINE_WATCH_MAX `8u`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lock_combine/lock_combine_core.h`

