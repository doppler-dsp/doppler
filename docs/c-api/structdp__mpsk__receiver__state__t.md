

# Struct dp\_mpsk\_receiver\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md)



_M-PSK receiver state._ [More...](#detailed-description)

* `#include <mpsk_receiver_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* | [**c**](#variable-c)  <br> |
|  double | [**centre\_freq**](#variable-centre_freq)  <br> |
|  union [**dp\_mpsk\_receiver\_state\_t**](structdp__mpsk__receiver__state__t.md) | [**fe**](#variable-fe)  <br> |
|  [**mpsk\_rx\_loops\_t**](structmpsk__rx__loops__t.md) | [**l**](#variable-l)  <br> |
|  [**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* | [**r**](#variable-r)  <br> |
|  int | [**real**](#variable-real)  <br> |
|  [**dp\_mpsk\_shadow\_t**](mpsk__receiver__core_8h.md#typedef-dp_mpsk_shadow_t) \* | [**shadow**](#variable-shadow)  <br> |












































## Detailed Description


Allocate with [**dp\_mpsk\_receiver\_create()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create) (complex input) or [**dp\_mpsk\_receiver\_create\_real()**](mpsk__receiver__core_8h.md#function-dp_mpsk_receiver_create_real) (real IF). Owns one matched front end (`fe`) and embeds the loops by value. Treat all fields as internal (use the getters); they are exposed for the inline sample loop. 


    
## Public Attributes Documentation




### variable c 

```C++
dp_ddc_state_t* dp_mpsk_receiver_state_t::c;
```



matched DDC: mix + cascade + MF. 
 


        

<hr>



### variable centre\_freq 

```C++
double dp_mpsk_receiver_state_t::centre_freq;
```



carrier center (cycles/sample), at the receiver's INPUT rate on both faces: set by create, moved by set\_norm\_freq(). 


        

<hr>



### variable fe 

```C++
union dp_mpsk_receiver_state_t dp_mpsk_receiver_state_t::fe;
```



The matched front end. Which arm is live is `real`, and nothing else reads it — the two step entry points each name their own arm. 


        

<hr>



### variable l 

```C++
mpsk_rx_loops_t dp_mpsk_receiver_state_t::l;
```



carrier + timing loops, demapper. 
 


        

<hr>



### variable r 

```C++
dp_ddcr_state_t* dp_mpsk_receiver_state_t::r;
```



matched DDCR: R2C + mix + cascade + MF. 
 


        

<hr>



### variable real 

```C++
int dp_mpsk_receiver_state_t::real;
```



0 = complex front end, 1 = real IF. 
 


        

<hr>



### variable shadow 

```C++
dp_mpsk_shadow_t* dp_mpsk_receiver_state_t::shadow;
```



log-only timing estimator, or NULL (the default). It reads the post-LO sample and writes only its own log, so it is not in the state blob. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_receiver_core.h`

