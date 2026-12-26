

# Struct dp\_carrier\_nda\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_carrier\_nda\_state\_t**](structdp__carrier__nda__state__t.md)



_NDA M-th-power carrier loop state._ [More...](#detailed-description)

* `#include <carrier_nda_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_boxcar\_state\_t**](structdp__boxcar__state__t.md) | [**arm**](#variable-arm)  <br> |
|  size\_t | [**arm\_len**](#variable-arm_len)  <br> |
|  uint32\_t | [**back\_n**](#variable-back_n)  <br> |
|  double | [**blk\_den**](#variable-blk_den)  <br> |
|  uint32\_t | [**blk\_len**](#variable-blk_len)  <br> |
|  uint32\_t | [**blk\_n**](#variable-blk_n)  <br> |
|  double | [**blk\_num**](#variable-blk_num)  <br> |
|  double | [**blk\_pfa**](#variable-blk_pfa)  <br> |
|  double | [**blk\_thr**](#variable-blk_thr)  <br> |
|  double | [**bn**](#variable-bn)  <br> |
|  uint32\_t | [**coast**](#variable-coast)  <br> |
|  double | [**ctl\_cyc**](#variable-ctl_cyc)  <br> |
|  int32\_t | [**den**](#variable-den)  <br> |
|  double | [**den\_alpha**](#variable-den_alpha)  <br> |
|  double | [**den\_gamma**](#variable-den_gamma)  <br> |
|  uint32\_t | [**held**](#variable-held)  <br> |
|  double | [**held\_blk\_den**](#variable-held_blk_den)  <br> |
|  uint32\_t | [**held\_blk\_n**](#variable-held_blk_n)  <br> |
|  double | [**held\_blk\_num**](#variable-held_blk_num)  <br> |
|  double | [**held\_error**](#variable-held_error)  <br> |
|  double | [**held\_integ**](#variable-held_integ)  <br> |
|  double | [**held\_lock**](#variable-held_lock)  <br> |
|  double | [**held\_pow\_avg**](#variable-held_pow_avg)  <br> |
|  double | [**held\_pow\_n**](#variable-held_pow_n)  <br> |
|  double | [**last\_error**](#variable-last_error)  <br> |
|  [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) | [**lf**](#variable-lf)  <br> |
|  double | [**lock**](#variable-lock)  <br> |
|  [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) | [**lockdet**](#variable-lockdet)  <br> |
|  int | [**m**](#variable-m)  <br> |
|  int | [**n**](#variable-n)  <br> |
|  [**dp\_lo\_state\_t**](structdp__lo__state__t.md) | [**nco**](#variable-nco)  <br> |
|  int32\_t | [**order**](#variable-order)  <br> |
|  double | [**pow\_avg**](#variable-pow_avg)  <br> |
|  double | [**pow\_n**](#variable-pow_n)  <br> |
|  double | [**seed\_norm\_freq**](#variable-seed_norm_freq)  <br> |
|  [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md) | [**sf**](#variable-sf)  <br> |
|  size\_t | [**sps**](#variable-sps)  <br> |
|  double | [**t\_upd**](#variable-t_upd)  <br> |
|  [**dp\_carrier\_nda\_tlm\_t**](structdp__carrier__nda__tlm__t.md) | [**tlm**](#variable-tlm)  <br> |
|  double | [**zeta**](#variable-zeta)  <br> |












































## Detailed Description


Allocate with [**dp\_carrier\_nda\_create()**](carrier__nda__core_8h.md#function-dp_carrier_nda_create), or embed by value and [**dp\_carrier\_nda\_init()**](carrier__nda__core_8h.md#function-dp_carrier_nda_init). The carrier NCO (`nco`) and PI loop (`lf`) are public sub-components so a composing receiver can drive the same NCO; treat the arm accumulator and the diagnostics as internal. 


    
## Public Attributes Documentation




### variable arm 

```C++
dp_boxcar_state_t dp_carrier_nda_state_t::arm;
```



I/Q boxcar moving-average arm (sps/n). 
 


        

<hr>



### variable arm\_len 

```C++
size_t dp_carrier_nda_state_t::arm_len;
```



moving-average window length (= sps / n). 


        

<hr>



### variable back\_n 

```C++
uint32_t dp_carrier_nda_state_t::back_n;
```



coming back from a coast with the rate held: 1 + the updates made so; 0 when the rate is not held. 
 


        

<hr>



### variable blk\_den 

```C++
double dp_carrier_nda_state_t::blk_den;
```



sum of I^2 + Q^2 in the current block. 
 


        

<hr>



### variable blk\_len 

```C++
uint32_t dp_carrier_nda_state_t::blk_len;
```



block lock: updates a block (0 = the EMA). 
 


        

<hr>



### variable blk\_n 

```C++
uint32_t dp_carrier_nda_state_t::blk_n;
```



updates in the current block. 
 


        

<hr>



### variable blk\_num 

```C++
double dp_carrier_nda_state_t::blk_num;
```



sum of I^2 - Q^2 in the current block. 
 


        

<hr>



### variable blk\_pfa 

```C++
double dp_carrier_nda_state_t::blk_pfa;
```



the false-alarm rate the threshold is for. 
 


        

<hr>



### variable blk\_thr 

```C++
double dp_carrier_nda_state_t::blk_thr;
```



its threshold on R (exact Beta, at blk\_pfa). 
 


        

<hr>



### variable bn 

```C++
double dp_carrier_nda_state_t::bn;
```



PLL loop noise bandwidth (retained). 
 


        

<hr>



### variable coast 

```C++
uint32_t dp_carrier_nda_state_t::coast;
```



1 while the loop is held. (Six 32-bit fields fill three words, so a whole-struct blob has no padding between them.) 
 


        

<hr>



### variable ctl\_cyc 

```C++
double dp_carrier_nda_state_t::ctl_cyc;
```



NCO control (cyc/sample) for next wipeoff. 


        

<hr>



### variable den 

```C++
int32_t dp_carrier_nda_state_t::den;
```



DP\_CARRIER\_NDA\_DEN\_\*: what divides the error. 
 


        

<hr>



### variable den\_alpha 

```C++
double dp_carrier_nda_state_t::den_alpha;
```



the averaged power's EMA weight a update. 
 


        

<hr>



### variable den\_gamma 

```C++
double dp_carrier_nda_state_t::den_gamma;
```



the unit form's design update SNR, linear. 
 


        

<hr>



### variable held 

```C++
uint32_t dp_carrier_nda_state_t::held;
```



1 once [**dp\_carrier\_nda\_hold\_here()**](carrier__nda__core_8h.md#function-dp_carrier_nda_hold_here) marked one, 2 for a third-order coast's own, else 0. 
 


        

<hr>



### variable held\_blk\_den 

```C++
double dp_carrier_nda_state_t::held_blk_den;
```



blk\_den. 
 


        

<hr>



### variable held\_blk\_n 

```C++
uint32_t dp_carrier_nda_state_t::held_blk_n;
```



the hold point: blk\_n. 
 


        

<hr>



### variable held\_blk\_num 

```C++
double dp_carrier_nda_state_t::held_blk_num;
```



blk\_num. 
 


        

<hr>



### variable held\_error 

```C++
double dp_carrier_nda_state_t::held_error;
```



last\_error. 
 


        

<hr>



### variable held\_integ 

```C++
double dp_carrier_nda_state_t::held_integ;
```



lf.integ, cycles an update. 
 


        

<hr>



### variable held\_lock 

```C++
double dp_carrier_nda_state_t::held_lock;
```



lock. 
 


        

<hr>



### variable held\_pow\_avg 

```C++
double dp_carrier_nda_state_t::held_pow_avg;
```



pow\_avg. 
 


        

<hr>



### variable held\_pow\_n 

```C++
double dp_carrier_nda_state_t::held_pow_n;
```



pow\_n. 
 


        

<hr>



### variable last\_error 

```C++
double dp_carrier_nda_state_t::last_error;
```



last phase discriminator (loop stress). 
 


        

<hr>



### variable lf 

```C++
dp_loop_filter_state_t dp_carrier_nda_state_t::lf;
```



2nd-order carrier PI loop. 
 


        

<hr>



### variable lock 

```C++
double dp_carrier_nda_state_t::lock;
```



EMA of the lock signal (1 = locked). 
 


        

<hr>



### variable lockdet 

```C++
dp_lockdet_state_t dp_carrier_nda_state_t::lockdet;
```



decision rule: thresholds + verify counters stepped on `lock` each sample (mirrors MpskReceiver's own pre-existing handover step on this same statistic). 
 


        

<hr>



### variable m 

```C++
int dp_carrier_nda_state_t::m;
```



constellation order M (2, 4, 8). 
 


        

<hr>



### variable n 

```C++
int dp_carrier_nda_state_t::n;
```



sets the MA window (= a 1/n-symbol box). 
 


        

<hr>



### variable nco 

```C++
dp_lo_state_t dp_carrier_nda_state_t::nco;
```



integer carrier NCO (uint32 phase). 
 


        

<hr>



### variable order 

```C++
int32_t dp_carrier_nda_state_t::order;
```



the filter in use: 2 (`lf`) or 3 (`sf`). 
 


        

<hr>



### variable pow\_avg 

```C++
double dp_carrier_nda_state_t::pow_avg;
```



running average of \|z\|^2 (averaged, unit). 
 


        

<hr>



### variable pow\_n 

```C++
double dp_carrier_nda_state_t::pow_n;
```



updates averaged so far: the boot's mean. 
 


        

<hr>



### variable seed\_norm\_freq 

```C++
double dp_carrier_nda_state_t::seed_norm_freq;
```



create-time carrier freq, for reset. 
 


        

<hr>



### variable sf 

```C++
dp_state_filter_state_t dp_carrier_nda_state_t::sf;
```



the third-order filter, in cycles an update; all zero at order 2. 
 


        

<hr>



### variable sps 

```C++
size_t dp_carrier_nda_state_t::sps;
```



samples per symbol. 
 


        

<hr>



### variable t\_upd 

```C++
double dp_carrier_nda_state_t::t_upd;
```



samples a loop update (1 = every sample). 
 


        

<hr>



### variable tlm 

```C++
dp_carrier_nda_tlm_t dp_carrier_nda_state_t::tlm;
```



live telemetry attachment; zeroed in blobs 


        

<hr>



### variable zeta 

```C++
double dp_carrier_nda_state_t::zeta;
```



damping factor (retained). 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/carrier_nda/carrier_nda_core.h`

