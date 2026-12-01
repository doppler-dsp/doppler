

# Struct dp\_mpsk\_shadow\_block\_t



[**ClassList**](annotated.md) **>** [**dp\_mpsk\_shadow\_block\_t**](structdp__mpsk__shadow__block__t.md)



_One logged block of the shadow timing estimator._ [More...](#detailed-description)

* `#include <mpsk_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**acq\_id**](#variable-acq_id)  <br> |
|  double | [**agc\_gain\_db**](#variable-agc_gain_db)  <br> |
|  uint64\_t | [**attempt\_id**](#variable-attempt_id)  <br> |
|  uint64\_t | [**attempt\_lo**](#variable-attempt_lo)  <br> |
|  uint64\_t | [**block\_id**](#variable-block_id)  <br> |
|  int | [**end**](#variable-end)  <br> |
|  double | [**eye**](#variable-eye)  <br> |
|  uint64\_t | [**first\_in**](#variable-first_in)  <br> |
|  uint64\_t | [**first\_lo**](#variable-first_lo)  <br> |
|  int | [**has\_rate**](#variable-has_rate)  <br> |
|  uint64\_t | [**in\_hash**](#variable-in_hash)  <br> |
|  uint64\_t | [**lo\_hash**](#variable-lo_hash)  <br> |
|  double | [**lock**](#variable-lock)  <br> |
|  int | [**locked**](#variable-locked)  <br> |
|  uint64\_t | [**n\_in**](#variable-n_in)  <br> |
|  uint64\_t | [**n\_lo**](#variable-n_lo)  <br> |
|  uint64\_t | [**nonfinite**](#variable-nonfinite)  <br> |
|  double | [**norm\_freq**](#variable-norm_freq)  <br> |
|  double | [**power**](#variable-power)  <br> |
|  double | [**power\_sum**](#variable-power_sum)  <br> |
|  double | [**quality**](#variable-quality)  <br> |
|  double | [**rate**](#variable-rate)  <br> |
|  uint64\_t | [**rx\_id**](#variable-rx_id)  <br> |
|  char | [**scene**](#variable-scene)  <br> |
|  double | [**symbols**](#variable-symbols)  <br> |
|  int | [**sync\_locked**](#variable-sync_locked)  <br> |
|  double | [**tau**](#variable-tau)  <br> |
|  double | [**timing\_ctrl**](#variable-timing_ctrl)  <br> |












































## Detailed Description


"Input" counts the receiver's input samples and "lo" the post-LO samples the estimator was handed, both from attach and both from 0. On the complex face they are the same count; on the real face the halfband gives one lo sample every second input. The values are the estimator's own, raw: no threshold is applied anywhere. 


    
## Public Attributes Documentation




### variable acq\_id 

```C++
uint64_t dp_mpsk_shadow_block_t::acq_id;
```



0, and one more after each receiver reset. 
 


        

<hr>



### variable agc\_gain\_db 

```C++
double dp_mpsk_shadow_block_t::agc_gain_db;
```



front-end AGC gain. 
 


        

<hr>



### variable attempt\_id 

```C++
uint64_t dp_mpsk_shadow_block_t::attempt_id;
```



0, and one more after each estimator reset (a receiver reset or a state restore). 
 


        

<hr>



### variable attempt\_lo 

```C++
uint64_t dp_mpsk_shadow_block_t::attempt_lo;
```



lo index of the attempt's first sample: the origin of the estimator's `eye`. 
 


        

<hr>



### variable block\_id 

```C++
uint64_t dp_mpsk_shadow_block_t::block_id;
```



running number, over dropped blocks too. 
 


        

<hr>



### variable end 

```C++
int dp_mpsk_shadow_block_t::end;
```



a [**dp\_mpsk\_shadow\_end\_t**](mpsk__receiver__core_8h.md#enum-dp_mpsk_shadow_end_t). 
 


        

<hr>



### variable eye 

```C++
double dp_mpsk_shadow_block_t::eye;
```



eye center on the lo index timeline, `attempt_lo + e.eye`; `attempt_lo` when the block has no power. 
 


        

<hr>



### variable first\_in 

```C++
uint64_t dp_mpsk_shadow_block_t::first_in;
```



input index of the block's first input. 
 


        

<hr>



### variable first\_lo 

```C++
uint64_t dp_mpsk_shadow_block_t::first_lo;
```



lo index of its first lo sample. 
 


        

<hr>



### variable has\_rate 

```C++
int dp_mpsk_shadow_block_t::has_rate;
```



1 when a previous block gave `rate`. 
 


        

<hr>



### variable in\_hash 

```C++
uint64_t dp_mpsk_shadow_block_t::in_hash;
```



FNV-1a of those input samples' bytes. 
 


        

<hr>



### variable lo\_hash 

```C++
uint64_t dp_mpsk_shadow_block_t::lo_hash;
```



FNV-1a of those lo samples' bytes. 
 


        

<hr>



### variable lock 

```C++
double dp_mpsk_shadow_block_t::lock;
```



carrier lock statistic. 
 


        

<hr>



### variable locked 

```C++
int dp_mpsk_shadow_block_t::locked;
```



carrier lock flag. 
 


        

<hr>



### variable n\_in 

```C++
uint64_t dp_mpsk_shadow_block_t::n_in;
```



inputs taken while it accumulated. 
 


        

<hr>



### variable n\_lo 

```C++
uint64_t dp_mpsk_shadow_block_t::n_lo;
```



lo samples handed to the estimator. 
 


        

<hr>



### variable nonfinite 

```C++
uint64_t dp_mpsk_shadow_block_t::nonfinite;
```



lo samples with a NaN or infinite part. 
 


        

<hr>



### variable norm\_freq 

```C++
double dp_mpsk_shadow_block_t::norm_freq;
```



carrier estimate, cycles an input sample. 
 


        

<hr>



### variable power 

```C++
double dp_mpsk_shadow_block_t::power;
```



the estimator's mean power. 
 


        

<hr>



### variable power\_sum 

```C++
double dp_mpsk_shadow_block_t::power_sum;
```



sum of \|y\|^2 over the converter outputs. 
 


        

<hr>



### variable quality 

```C++
double dp_mpsk_shadow_block_t::quality;
```



the estimator's quality. 
 


        

<hr>



### variable rate 

```C++
double dp_mpsk_shadow_block_t::rate;
```



its rate; meaningful when `has_rate`. 
 


        

<hr>



### variable rx\_id 

```C++
uint64_t dp_mpsk_shadow_block_t::rx_id;
```



the caller's id, given at attach. 
 


        

<hr>



### variable scene 

```C++
char dp_mpsk_shadow_block_t::scene[32];
```



the label in force at the block's last sample. 


        

<hr>



### variable symbols 

```C++
double dp_mpsk_shadow_block_t::symbols;
```



estimator symbols in the block. 
 


        

<hr>



### variable sync\_locked 

```C++
int dp_mpsk_shadow_block_t::sync_locked;
```



timing lock flag. 
 


        

<hr>



### variable tau 

```C++
double dp_mpsk_shadow_block_t::tau;
```



the estimator's tau. 
 


        

<hr>



### variable timing\_ctrl 

```C++
double dp_mpsk_shadow_block_t::timing_ctrl;
```



the timing loop's rate control. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_receiver_core.h`

