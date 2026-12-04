

# Struct dp\_loop\_bn\_twin\_t



[**ClassList**](annotated.md) **>** [**dp\_loop\_bn\_twin\_t**](structdp__loop__bn__twin__t.md)



_What_ [_**dp\_loop\_bn\_twin()**_](measure__core_8h.md#function-dp_loop_bn_twin) _reads: one-sided Bn T from the timing difference of a noisy loop and a noiseless twin, its 95% interval, and the quantities a reader needs to judge it._[More...](#detailed-description)

* `#include <measure_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**batch**](#variable-batch)  <br> |
|  size\_t | [**batches**](#variable-batches)  <br> |
|  double | [**bn**](#variable-bn)  <br> |
|  double | [**hi**](#variable-hi)  <br> |
|  double | [**k\_pair**](#variable-k_pair)  <br> |
|  double | [**k\_pair\_hi**](#variable-k_pair_hi)  <br> |
|  double | [**k\_pair\_lo**](#variable-k_pair_lo)  <br> |
|  double | [**lo**](#variable-lo)  <br> |
|  int | [**plateau**](#variable-plateau)  <br> |
|  int | [**plateau\_w**](#variable-plateau_w)  <br> |
|  size\_t | [**records**](#variable-records)  <br> |
|  double | [**s\_d**](#variable-s_d)  <br> |
|  double | [**s\_d\_half**](#variable-s_d_half)  <br> |
|  double | [**s\_w**](#variable-s_w)  <br> |
|  double | [**s\_w\_half**](#variable-s_w_half)  <br> |
|  double | [**se**](#variable-se)  <br> |
|  int | [**status**](#variable-status)  <br> |
|  double | [**var\_d**](#variable-var_d)  <br> |
|  size\_t | [**w\_batch**](#variable-w_batch)  <br> |












































## Detailed Description


`bn` is in cycles per symbol, one-sided, as [**dp\_loop\_bn\_t::bn**](structdp__loop__bn__t.md#variable-bn). `lo`/`hi` are the 95% interval (a leave-one-record-out jackknife, t on `records - 1` degrees of freedom, centred on `bn`): the STATISTICAL part only. `s_d`, `s_w` are TWO-sided densities at f = 0 per symbol (the long-run variance, the sum of the autocovariances), by batch means. `plateau` is 1 when the batch-means estimate has stopped moving: \|S(batch) - S(batch/2)\| is at most 2% of S(batch/2); 0 means `bn` is NOT RESOLVED at this record length (use longer records or a longer batch). `k_pair` is the loop's small-signal gain sqrt(s\_w / s\_d), NAN when no open-pair readings were given. 


    
## Public Attributes Documentation




### variable batch 

```C++
size_t dp_loop_bn_twin_t::batch;
```



batch length used for d 
 


        

<hr>



### variable batches 

```C++
size_t dp_loop_bn_twin_t::batches;
```



batches in all records 
 


        

<hr>



### variable bn 

```C++
double dp_loop_bn_twin_t::bn;
```



one-sided Bn T, cycles/symbol 
 


        

<hr>



### variable hi 

```C++
double dp_loop_bn_twin_t::hi;
```



95% statistical interval, high 
 


        

<hr>



### variable k\_pair 

```C++
double dp_loop_bn_twin_t::k_pair;
```



sqrt (s\_w / s\_d), or NAN 
 


        

<hr>



### variable k\_pair\_hi 

```C++
double dp_loop_bn_twin_t::k_pair_hi;
```



k\_pair's 95% interval, high 
 


        

<hr>



### variable k\_pair\_lo 

```C++
double dp_loop_bn_twin_t::k_pair_lo;
```



k\_pair's 95% interval, low (records unit) 
 


        

<hr>



### variable lo 

```C++
double dp_loop_bn_twin_t::lo;
```



95% statistical interval, low 
 


        

<hr>



### variable plateau 

```C++
int dp_loop_bn_twin_t::plateau;
```



1: s\_d plateau reached; 0: NOT RESOLVED 
 


        

<hr>



### variable plateau\_w 

```C++
int dp_loop_bn_twin_t::plateau_w;
```



the same for s\_w (1 when no w) 
 


        

<hr>



### variable records 

```C++
size_t dp_loop_bn_twin_t::records;
```



records of d 
 


        

<hr>



### variable s\_d 

```C++
double dp_loop_bn_twin_t::s_d;
```



two-sided S\_d(0), per symbol, at `batch` 
 


        

<hr>



### variable s\_d\_half 

```C++
double dp_loop_bn_twin_t::s_d_half;
```



the same at batch / 2 (plateau check) 
 


        

<hr>



### variable s\_w 

```C++
double dp_loop_bn_twin_t::s_w;
```



two-sided S\_w(0) of the open pair (or NAN) 


        

<hr>



### variable s\_w\_half 

```C++
double dp_loop_bn_twin_t::s_w_half;
```



the same at w\_batch / 2 (or NAN) 
 


        

<hr>



### variable se 

```C++
double dp_loop_bn_twin_t::se;
```



jackknife standard error 
 


        

<hr>



### variable status 

```C++
int dp_loop_bn_twin_t::status;
```



DP\_LOOP\_BN\_\* 
 


        

<hr>



### variable var\_d 

```C++
double dp_loop_bn_twin_t::var_d;
```



mean per-record variance of d 
 


        

<hr>



### variable w\_batch 

```C++
size_t dp_loop_bn_twin_t::w_batch;
```



batch length used for w (0 when no w) 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/measure/measure_core.h`

