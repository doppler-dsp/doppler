

# Struct dp\_loop\_bn\_t



[**ClassList**](annotated.md) **>** [**dp\_loop\_bn\_t**](structdp__loop__bn__t.md)



_What_ [_**dp\_loop\_bn()**_](measure__core_8h.md#function-dp_loop_bn) _reads: one-sided Bn T, its 95% interval, and the quantities a reader needs to judge it._[More...](#detailed-description)

* `#include <measure_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**bn**](#variable-bn)  <br> |
|  double | [**decade\_share**](#variable-decade_share)  <br> |
|  double | [**dof**](#variable-dof)  <br> |
|  double | [**h\_low**](#variable-h_low)  <br> |
|  double | [**hi**](#variable-hi)  <br> |
|  double | [**lo**](#variable-lo)  <br> |
|  size\_t | [**neg\_bins**](#variable-neg_bins)  <br> |
|  double | [**phase\_low**](#variable-phase_low)  <br> |
|  double | [**r1**](#variable-r1)  <br> |
|  size\_t | [**records**](#variable-records)  <br> |
|  double | [**se**](#variable-se)  <br> |
|  size\_t | [**segments**](#variable-segments)  <br> |
|  int | [**status**](#variable-status)  <br> |












































## Detailed Description


`bn` is in cycles per symbol (per sample of the arrays), the convention of a loop's own `bn` ([**dp\_loop\_filter\_init()**](loop__filter__core_8h.md#function-dp_loop_filter_init), [**dp\_ratesync\_create()**](ratesync__core_8h.md#function-dp_ratesync_create)): the one-sided integral of \|H(f)\|^2 over frequencies 0 to 1/2. `lo`/`hi` are the 95% interval, a leave-one-record-out jackknife of the estimator, t on `records - 1` degrees of freedom, centred on `bn`. `h_low`/`phase_low` are the mean H at bins 1-3 (magnitude and phase, radians). `decade_share` is the share of `bn` from each decade of bin index. `neg_bins` counts bins whose bias-corrected \|H\|^2 came out negative: they are summed as they are, never clipped to 0 (clipping biases `bn` up). `r1` is the lag-1 correlation of the per-segment estimates, a diagnostic only. 


    
## Public Attributes Documentation




### variable bn 

```C++
double dp_loop_bn_t::bn;
```



one-sided Bn T, cycles/symbol 


        

<hr>



### variable decade\_share 

```C++
double dp_loop_bn_t::decade_share[DP_LOOP_BN_DECADES];
```



share of bn per decade 
 


        

<hr>



### variable dof 

```C++
double dp_loop_bn_t::dof;
```



records - 1 
 


        

<hr>



### variable h\_low 

```C++
double dp_loop_bn_t::h_low[3];
```



\|H\| at bins 1-3 
 


        

<hr>



### variable hi 

```C++
double dp_loop_bn_t::hi;
```



95% interval, high 
 


        

<hr>



### variable lo 

```C++
double dp_loop_bn_t::lo;
```



95% interval, low 
 


        

<hr>



### variable neg\_bins 

```C++
size_t dp_loop_bn_t::neg_bins;
```



negative \|H\|^2 bins 
 


        

<hr>



### variable phase\_low 

```C++
double dp_loop_bn_t::phase_low[3];
```



arg H at bins 1-3, radians 
 


        

<hr>



### variable r1 

```C++
double dp_loop_bn_t::r1;
```



lag-1 correlation (diag.) 
 


        

<hr>



### variable records 

```C++
size_t dp_loop_bn_t::records;
```



S, the records 
 


        

<hr>



### variable se 

```C++
double dp_loop_bn_t::se;
```



jackknife standard error 
 


        

<hr>



### variable segments 

```C++
size_t dp_loop_bn_t::segments;
```



M, the segments per record 
 


        

<hr>



### variable status 

```C++
int dp_loop_bn_t::status;
```



DP\_LOOP\_BN\_\* 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/measure/measure_core.h`

