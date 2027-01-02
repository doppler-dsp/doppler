

# Struct dp\_mpsk\_rx\_tlm\_t



[**ClassList**](annotated.md) **>** [**dp\_mpsk\_rx\_tlm\_t**](structdp__mpsk__rx__tlm__t.md)



_Telemetry attachment for the receiver's own seven probes._ [More...](#detailed-description)

* `#include <mpsk_rx_loops.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**ctx**](#variable-ctx)  <br> |
|  int32\_t | [**id\_block**](#variable-id_block)  <br> |
|  int32\_t | [**id\_e**](#variable-id_e)  <br> |
|  int32\_t | [**id\_freq**](#variable-id_freq)  <br> |
|  int32\_t | [**id\_lock**](#variable-id_lock)  <br> |
|  int32\_t | [**id\_locked**](#variable-id_locked)  <br> |
|  int32\_t | [**id\_nco**](#variable-id_nco)  <br> |
|  int32\_t | [**id\_sym\_i**](#variable-id_sym_i)  <br> |
|  int32\_t | [**id\_sym\_q**](#variable-id_sym_q)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**symbol**](#variable-symbol)  <br> |












































## Detailed Description


The lock EMA, four carrier-loop probes and the recovered symbol's I and Q; the timing loop's probes ride its own attachment inside [**dp\_ratesync\_loop\_t**](structdp__ratesync__loop__t.md). Probe ids are valid only while `ctx` is non-NULL. 


    
## Public Attributes Documentation




### variable ctx 

```C++
dp_tlm_t* dp_mpsk_rx_tlm_t::ctx;
```



NULL = detached 
 


        

<hr>



### variable id\_block 

```C++
int32_t dp_mpsk_rx_tlm_t::id_block[4];
```



A composer's own probes on the symbol, -1 without one: the carrier lock's flag, its ratio, and that ratio's two sums. It registers them after the attach. 


        

<hr>



### variable id\_e 

```C++
int32_t dp_mpsk_rx_tlm_t::id_e;
```



"&lt;prefix&gt;.car.e" — carrier disc 
 


        

<hr>



### variable id\_freq 

```C++
int32_t dp_mpsk_rx_tlm_t::id_freq;
```



"&lt;prefix&gt;.car.freq" — integrator only 
 


        

<hr>



### variable id\_lock 

```C++
int32_t dp_mpsk_rx_tlm_t::id_lock;
```



"&lt;prefix&gt;.lock" — carrier lock EMA 


        

<hr>



### variable id\_locked 

```C++
int32_t dp_mpsk_rx_tlm_t::id_locked;
```



"&lt;prefix&gt;.car.locked" — lockdet flag 
 


        

<hr>



### variable id\_nco 

```C++
int32_t dp_mpsk_rx_tlm_t::id_nco;
```



"&lt;prefix&gt;.car.nco" — the SUM that actually drives the LO 
 


        

<hr>



### variable id\_sym\_i 

```C++
int32_t dp_mpsk_rx_tlm_t::id_sym_i;
```



"&lt;prefix&gt;.sym.i" — recovered symbol, real 
 


        

<hr>



### variable id\_sym\_q 

```C++
int32_t dp_mpsk_rx_tlm_t::id_sym_q;
```



"&lt;prefix&gt;.sym.q" — recovered symbol, imag 
 


        

<hr>



### variable symbol 

```C++
dp_tlm_event_t dp_mpsk_rx_tlm_t::symbol;
```



A symbol came out: both loops' enable. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/mpsk_receiver/mpsk_rx_loops.h`

