

# Struct dp\_mpsk\_rx\_loops\_t



[**ClassList**](annotated.md) **>** [**dp\_mpsk\_rx\_loops\_t**](structdp__mpsk__rx__loops__t.md)



_The receiver's loops: timing, carrier, demapper._ 

* `#include <mpsk_rx_loops.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**blk\_den**](#variable-blk_den)  <br> |
|  uint32\_t | [**blk\_len**](#variable-blk_len)  <br> |
|  uint32\_t | [**blk\_n**](#variable-blk_n)  <br> |
|  double | [**blk\_num**](#variable-blk_num)  <br> |
|  double | [**bn\_agc\_ratio**](#variable-bn_agc_ratio)  <br> |
|  double | [**bn\_carrier**](#variable-bn_carrier)  <br> |
|  double | [**car\_error**](#variable-car_error)  <br> |
|  [**dp\_loop\_filter\_state\_t**](structdp__loop__filter__state__t.md) | [**car\_lf**](#variable-car_lf)  <br> |
|  [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md) | [**car\_lock**](#variable-car_lock)  <br> |
|  int | [**differential**](#variable-differential)  <br> |
|  double | [**freq\_ctrl**](#variable-freq_ctrl)  <br> |
|  double | [**freq\_scale**](#variable-freq_scale)  <br> |
|  int | [**have\_prev\_idx**](#variable-have_prev_idx)  <br> |
|  double | [**lo\_sps**](#variable-lo_sps)  <br> |
|  double | [**lock**](#variable-lock)  <br> |
|  int64\_t | [**lock\_time**](#variable-lock_time)  <br> |
|  int | [**m**](#variable-m)  <br> |
|  size\_t | [**m\_out**](#variable-m_out)  <br> |
|  unsigned | [**prev\_idx**](#variable-prev_idx)  <br> |
|  double | [**sps**](#variable-sps)  <br> |
|  size\_t | [**sym\_count**](#variable-sym_count)  <br> |
|  float \_Complex | [**sym\_rot**](#variable-sym_rot)  <br> |
|  [**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md) | [**timing**](#variable-timing)  <br> |
|  [**dp\_mpsk\_rx\_tlm\_t**](structdp__mpsk__rx__tlm__t.md) | [**tlm**](#variable-tlm)  <br> |
|  double | [**zeta**](#variable-zeta)  <br> |












































## Public Attributes Documentation




### variable blk\_den 

```C++
double dp_mpsk_rx_loops_t::blk_den;
```



sum of I^2 + Q^2 in it. 
 


        

<hr>



### variable blk\_len 

```C++
uint32_t dp_mpsk_rx_loops_t::blk_len;
```



block lock: symbols a block; 0 = the EMA. Set once by the owner's create(). 
 


        

<hr>



### variable blk\_n 

```C++
uint32_t dp_mpsk_rx_loops_t::blk_n;
```



symbols in the current block. 
 


        

<hr>



### variable blk\_num 

```C++
double dp_mpsk_rx_loops_t::blk_num;
```



sum of I^2 - Q^2 in it. 
 


        

<hr>



### variable bn\_agc\_ratio 

```C++
double dp_mpsk_rx_loops_t::bn_agc_ratio;
```



AGC bandwidth as a fraction of the slowest loop; see [**dp\_mpsk\_rx\_agc\_bn()**](mpsk__rx__loops_8h.md#function-dp_mpsk_rx_agc_bn). 
 


        

<hr>



### variable bn\_carrier 

```C++
double dp_mpsk_rx_loops_t::bn_carrier;
```



carrier loop noise bandwidth (per symbol). 
 


        

<hr>



### variable car\_error 

```C++
double dp_mpsk_rx_loops_t::car_error;
```



last carrier phase discriminator (stress). 
 


        

<hr>



### variable car\_lf 

```C++
dp_loop_filter_state_t dp_mpsk_rx_loops_t::car_lf;
```



2nd-order carrier PI loop. 
 


        

<hr>



### variable car\_lock 

```C++
dp_lockdet_state_t dp_mpsk_rx_loops_t::car_lock;
```



de-chattered binary carrier lock. 
 


        

<hr>



### variable differential 

```C++
int dp_mpsk_rx_loops_t::differential;
```



bits(): differential demap. 
 


        

<hr>



### variable freq\_ctrl 

```C++
double dp_mpsk_rx_loops_t::freq_ctrl;
```



carrier command now applied, cycles/sample at the LO's own rate. 
 


        

<hr>



### variable freq\_scale 

```C++
double dp_mpsk_rx_loops_t::freq_scale;
```



loop-filter output -&gt; freq\_ctrl; rad/symbol to cycles per LO sample, set once at init. 
 


        

<hr>



### variable have\_prev\_idx 

```C++
int dp_mpsk_rx_loops_t::have_prev_idx;
```



differential: prev\_idx valid. 
 


        

<hr>



### variable lo\_sps 

```C++
double dp_mpsk_rx_loops_t::lo_sps;
```



samples per symbol at the LO's own rate. 
 


        

<hr>



### variable lock 

```C++
double dp_mpsk_rx_loops_t::lock;
```



EMA of the carrier lock signal. 
 


        

<hr>



### variable lock\_time 

```C++
int64_t dp_mpsk_rx_loops_t::lock_time;
```



sym\_count when carrier lock was first declared, or -1 if never. Running state. 
 


        

<hr>



### variable m 

```C++
int dp_mpsk_rx_loops_t::m;
```



constellation order M (2, 4, 8). 
 


        

<hr>



### variable m\_out 

```C++
size_t dp_mpsk_rx_loops_t::m_out;
```



terminal outputs per symbol. 
 


        

<hr>



### variable prev\_idx 

```C++
unsigned dp_mpsk_rx_loops_t::prev_idx;
```



differential: prev sliced index. 
 


        

<hr>



### variable sps 

```C++
double dp_mpsk_rx_loops_t::sps;
```



samples per symbol at the receiver's input. 
 


        

<hr>



### variable sym\_count 

```C++
size_t dp_mpsk_rx_loops_t::sym_count;
```



symbols emitted; also dates `lock_time`. 
 


        

<hr>



### variable sym\_rot 

```C++
float _Complex dp_mpsk_rx_loops_t::sym_rot;
```



exp(j\*phi0): NDA grid -&gt; slicer. 
 


        

<hr>



### variable timing 

```C++
dp_ratesync_loop_t dp_mpsk_rx_loops_t::timing;
```



the shared timing loop -&gt; rate\_ctrl. 
 


        

<hr>



### variable tlm 

```C++
dp_mpsk_rx_tlm_t dp_mpsk_rx_loops_t::tlm;
```



live attachment; zeroed in state blobs. 
 


        

<hr>



### variable zeta 

```C++
double dp_mpsk_rx_loops_t::zeta;
```



damping factor for both loops. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_rx_loops.h`

