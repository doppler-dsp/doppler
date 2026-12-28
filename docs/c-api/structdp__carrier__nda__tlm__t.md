

# Struct dp\_carrier\_nda\_tlm\_t



[**ClassList**](annotated.md) **>** [**dp\_carrier\_nda\_tlm\_t**](structdp__carrier__nda__tlm__t.md)



_Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — the probe site is then a single predicted-not-taken branch per block loop. Zeroed in state blobs and preserved across set\_state (DP\_DEFINE\_POD\_STATE\_TLM)._ 

* `#include <carrier_nda_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**ctx**](#variable-ctx)  <br> |
|  int32\_t | [**id\_e**](#variable-id_e)  <br> |
|  int32\_t | [**id\_freq**](#variable-id_freq)  <br> |
|  int32\_t | [**id\_lock**](#variable-id_lock)  <br> |
|  int32\_t | [**id\_locked**](#variable-id_locked)  <br> |
|  int32\_t | [**id\_nco**](#variable-id_nco)  <br> |
|  int32\_t | [**id\_rate**](#variable-id_rate)  <br> |
|  int32\_t | [**id\_rate\_held**](#variable-id_rate_held)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**update**](#variable-update)  <br> |












































## Public Attributes Documentation




### variable ctx 

```C++
dp_tlm_t* dp_carrier_nda_tlm_t::ctx;
```



NULL = detached 
 


        

<hr>



### variable id\_e 

```C++
int32_t dp_carrier_nda_tlm_t::id_e;
```



"&lt;prefix&gt;.e" — M-th-power phase error 


        

<hr>



### variable id\_freq 

```C++
int32_t dp_carrier_nda_tlm_t::id_freq;
```



"&lt;prefix&gt;.freq" — tracked carrier freq 
 


        

<hr>



### variable id\_lock 

```C++
int32_t dp_carrier_nda_tlm_t::id_lock;
```



"&lt;prefix&gt;.lock" — lock-signal EMA 
 


        

<hr>



### variable id\_locked 

```C++
int32_t dp_carrier_nda_tlm_t::id_locked;
```



"&lt;prefix&gt;.locked" — lockdet flag 0/1 
 


        

<hr>



### variable id\_nco 

```C++
int32_t dp_carrier_nda_tlm_t::id_nco;
```



"&lt;prefix&gt;.nco" — the full NCO command 
 


        

<hr>



### variable id\_rate 

```C++
int32_t dp_carrier_nda_tlm_t::id_rate;
```



"&lt;prefix&gt;.freq\_rate" — the rate in use 
 


        

<hr>



### variable id\_rate\_held 

```C++
int32_t dp_carrier_nda_tlm_t::id_rate_held;
```



"&lt;prefix&gt;.freq\_rate\_held" — a coast's 


        

<hr>



### variable update 

```C++
dp_tlm_event_t dp_carrier_nda_tlm_t::update;
```



The loop updated: the probes' enable. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/carrier_nda/carrier_nda_core.h`

