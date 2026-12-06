

# Struct ratesync\_loop\_t



[**ClassList**](annotated.md) **>** [**ratesync\_loop\_t**](structratesync__loop__t.md)



_The symbol-timing loop, independent of what feeds it._ [More...](#detailed-description)

* `#include <ratesync_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**acquires**](#variable-acquires)  <br> |
|  size\_t | [**avgs**](#variable-avgs)  <br> |
|  double | [**bn**](#variable-bn)  <br> |
|  double | [**ctrl**](#variable-ctrl)  <br> |
|  size\_t | [**dec\_n**](#variable-dec_n)  <br> |
|  int | [**dec\_prev**](#variable-dec_prev)  <br> |
|  size\_t | [**dec\_trans**](#variable-dec_trans)  <br> |
|  int | [**had\_lock**](#variable-had_lock)  <br> |
|  int | [**have\_prev**](#variable-have_prev)  <br> |
|  double | [**last\_error**](#variable-last_error)  <br> |
|  [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) | [**lf**](#variable-lf)  <br> |
|  [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) | [**lock**](#variable-lock)  <br> |
|  size\_t | [**lock\_count**](#variable-lock_count)  <br> |
|  double | [**lock\_stat**](#variable-lock_stat)  <br> |
|  double | [**lock\_sum**](#variable-lock_sum)  <br> |
|  size\_t | [**m**](#variable-m)  <br> |
|  uint32\_t | [**miss\_run**](#variable-miss_run)  <br> |
|  size\_t | [**out\_count**](#variable-out_count)  <br> |
|  int | [**present**](#variable-present)  <br> |
|  float \_Complex | [**prev\_on**](#variable-prev_on)  <br> |
|  size\_t | [**prime\_left**](#variable-prime_left)  <br> |
|  size\_t | [**prime\_taps**](#variable-prime_taps)  <br> |
|  double | [**rate\_est**](#variable-rate_est)  <br> |
|  float \_Complex | [**ring**](#variable-ring)  <br> |
|  size\_t | [**ring\_n**](#variable-ring_n)  <br> |
|  size\_t | [**seed\_left**](#variable-seed_left)  <br> |
|  double | [**sps**](#variable-sps)  <br> |
|  int | [**state**](#variable-state)  <br> |
|  int | [**ted**](#variable-ted)  <br> |
|  double | [**ted\_scale**](#variable-ted_scale)  <br> |
|  const [**resamp\_state\_t**](structresamp__state__t.md) \* | [**term**](#variable-term)  <br> |
|  double | [**term\_rate**](#variable-term_rate)  <br> |
|  [**ratesync\_tlm\_t**](structratesync__tlm__t.md) | [**tlm**](#variable-tlm)  <br> |
|  double | [**zeta**](#variable-zeta)  <br> |












































## Detailed Description


Everything RateSync does _after_ the cascade emits an output: the strobe ring, the TED, the PI loop, the lock detector and the telemetry. It holds no filter and no cascade — it consumes a stream of terminal-stage outputs and produces a per-input rate deviation (`ctrl`) for whoever owns the accumulator those outputs came from.


That split is what lets a receiver reuse this loop verbatim. RateSync owns a `RateConverter` and steers it directly; MpskReceiver owns a `Ddc`/`Ddcr` (mix + the same cascade) and steers the _same_ accumulator through the DDC's `rate_ctrl` port. Both drive one implementation of the timing loop, so a fix to the TED or the normaliser reaches both — the two are not peers that can drift apart.


The loop must be told the geometry of the accumulator it is steering ([**dp\_ratesync\_loop\_set\_cascade()**](ratesync__core_8h.md#function-dp_ratesync_loop_set_cascade)): the terminal stage's own rate, because that is the scale `ctrl` is referenced to, and the terminal bank's tap count, because that is how many outputs are delay-line fill rather than signal. 


    
## Public Attributes Documentation




### variable acquires 

```C++
int ratesync_loop_t::acquires;
```



1: the owner has an estimator and seeds this loop ([**dp\_ratesync\_loop\_set\_acquisition()**](ratesync__core_8h.md#function-dp_ratesync_loop_set_acquisition)), so the loop starts in acquiring and leaves tracking on a lost lock; 0: tracking only. 
 


        

<hr>



### variable avgs 

```C++
size_t ratesync_loop_t::avgs;
```



non-coherent block size (looks/decision). 
 


        

<hr>



### variable bn 

```C++
double ratesync_loop_t::bn;
```



loop noise bandwidth (retained). 
 


        

<hr>



### variable ctrl 

```C++
double ratesync_loop_t::ctrl;
```



per-input rate deviation now applied. 
 


        

<hr>



### variable dec\_n 

```C++
size_t ratesync_loop_t::dec_n;
```



decisions noted in this window. 
 


        

<hr>



### variable dec\_prev 

```C++
int ratesync_loop_t::dec_prev;
```



last decision in this window; -1 = none yet. 
 


        

<hr>



### variable dec\_trans 

```C++
size_t ratesync_loop_t::dec_trans;
```



transitions between the window's decisions. 
 


        

<hr>



### variable had\_lock 

```C++
int ratesync_loop_t::had_lock;
```



lock has declared since tracking was entered. 


        

<hr>



### variable have\_prev 

```C++
int ratesync_loop_t::have_prev;
```



a previous on-time strobe exists. 
 


        

<hr>



### variable last\_error 

```C++
double ratesync_loop_t::last_error;
```



last normalised TED error. 
 


        

<hr>



### variable lf 

```C++
dp_loop_filter_state_t ratesync_loop_t::lf;
```



2nd-order timing PI loop. 
 


        

<hr>



### variable lock 

```C++
dp_lockdet_state_t ratesync_loop_t::lock;
```



declare/drop rule stepped on lock\_stat. 
 


        

<hr>



### variable lock\_count 

```C++
size_t ratesync_loop_t::lock_count;
```



looks accumulated in the current block. 
 


        

<hr>



### variable lock\_stat 

```C++
double ratesync_loop_t::lock_stat;
```



last block-averaged lock\_signal. 
 


        

<hr>



### variable lock\_sum 

```C++
double ratesync_loop_t::lock_sum;
```



running sum over the current avgs block. 
 


        

<hr>



### variable m 

```C++
size_t ratesync_loop_t::m;
```



terminal outputs per symbol (&gt;= 2, even). 
 


        

<hr>



### variable miss\_run 

```C++
uint32_t ratesync_loop_t::miss_run;
```



decisions in a row that were not hits, while lock has not declared. 
 


        

<hr>



### variable out\_count 

```C++
size_t ratesync_loop_t::out_count;
```



terminal outputs seen (mod m: strobe phase). 
 


        

<hr>



### variable present 

```C++
int ratesync_loop_t::present;
```



the owner's presence input, as given ([**dp\_ratesync\_loop\_set\_presence()**](ratesync__core_8h.md#function-dp_ratesync_loop_set_presence)): non-zero is present. 
 


        

<hr>



### variable prev\_on 

```C++
float _Complex ratesync_loop_t::prev_on;
```



previous on-time strobe. 
 


        

<hr>



### variable prime\_left 

```C++
size_t ratesync_loop_t::prime_left;
```



strobes still to discard (cascade filling). 
 


        

<hr>



### variable prime\_taps 

```C++
size_t ratesync_loop_t::prime_taps;
```



terminal bank taps; sets the prime length. 
 


        

<hr>



### variable rate\_est 

```C++
double ratesync_loop_t::rate_est;
```



smoothed tracked samples/symbol. 
 


        

<hr>



### variable ring 

```C++
float _Complex ratesync_loop_t::ring[RATESYNC_MAX_M/2+1];
```



Newest-first ring of the last m/2+1 outputs: the transition gate is m/2 outputs behind the on-time strobe, so it is simply the element at index m/2. (Written without brackets on purpose: mkdoxy renders this comment into markdown, where a bare `name[i]` parses as a link reference and fails the strict docs build.) 


        

<hr>



### variable ring\_n 

```C++
size_t ratesync_loop_t::ring_n;
```



valid entries in the ring (saturates at m/2 + 1); 0 after reset. 


        

<hr>



### variable seed\_left 

```C++
size_t ratesync_loop_t::seed_left;
```



outputs until a seed is behind the loop: the seed's control is applied while this is above `m`, and the loop stays open until it is 0. 
 


        

<hr>



### variable sps 

```C++
double ratesync_loop_t::sps;
```



nominal samples per symbol (any double). 
 


        

<hr>



### variable state 

```C++
int ratesync_loop_t::state;
```



ratesync\_lifecycle\_t. 
 


        

<hr>



### variable ted 

```C++
int ratesync_loop_t::ted;
```



RATESYNC\_TED\_GARDNER / \_DTTL. 
 


        

<hr>



### variable ted\_scale 

```C++
double ratesync_loop_t::ted_scale;
```



Reciprocal of the detector's own slope against this pulse ([**dp\_symsync\_ted\_slope()**](symsync__core_8h.md#function-dp_symsync_ted_slope)), computed once by [**dp\_ratesync\_loop\_bind\_cascade()**](ratesync__core_8h.md#function-dp_ratesync_loop_bind_cascade). The hot path MULTIPLIES by it: a divide, and the running power estimate it would have divided by, are both construct-time work masquerading as per-symbol work. 


        

<hr>



### variable term 

```C++
const resamp_state_t* ratesync_loop_t::term;
```



The terminal stage itself, borrowed for TELEMETRY ONLY: the loop steers this accumulator but does not own it, and `mu` — the sampling phase the steering produces — is otherwise unobservable from outside the cascade. NULL when the owner bound the geometry by hand ([**dp\_ratesync\_loop\_set\_cascade()**](ratesync__core_8h.md#function-dp_ratesync_loop_set_cascade)) rather than from a cascade; the probe then reports 0. Never dereferenced on the hot path. 


        

<hr>



### variable term\_rate 

```C++
double ratesync_loop_t::term_rate;
```



terminal stage's own rate; the ctrl scale. 
 


        

<hr>



### variable tlm 

```C++
ratesync_tlm_t ratesync_loop_t::tlm;
```



live telemetry attachment; zeroed in blobs. 
 


        

<hr>



### variable zeta 

```C++
double ratesync_loop_t::zeta;
```



damping factor (retained). 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ratesync/ratesync_core.h`

