

# Struct dp\_dll\_tlm\_t



[**ClassList**](annotated.md) **>** [**dp\_dll\_tlm\_t**](structdp__dll__tlm__t.md)



_Telemetry attachment: a borrowed context + this object's probe ids. NULL ctx (the default) means detached — every probe site is then a single predicted-not-taken branch per code epoch. Zeroed in state blobs and preserved across set\_state (the hand-written triplet treats it like the borrowed_ `code` _)._

* `#include <dll_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**ctx**](#variable-ctx)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**epoch**](#variable-epoch)  <br> |
|  int32\_t | [**id\_e**](#variable-id_e)  <br> |
|  int32\_t | [**id\_early**](#variable-id_early)  <br> |
|  int32\_t | [**id\_late**](#variable-id_late)  <br> |
|  int32\_t | [**id\_lock**](#variable-id_lock)  <br> |
|  int32\_t | [**id\_locked**](#variable-id_locked)  <br> |
|  int32\_t | [**id\_nco**](#variable-id_nco)  <br> |
|  int32\_t | [**id\_opwr**](#variable-id_opwr)  <br> |
|  int32\_t | [**id\_pamp**](#variable-id_pamp)  <br> |
|  int32\_t | [**id\_rate**](#variable-id_rate)  <br> |
|  int32\_t | [**id\_s\_aid**](#variable-id_s_aid)  <br> |
|  int32\_t | [**id\_s\_ctrl**](#variable-id_s_ctrl)  <br> |
|  int32\_t | [**id\_s\_e**](#variable-id_s_e)  <br> |
|  int32\_t | [**id\_s\_integ**](#variable-id_s_integ)  <br> |
|  int32\_t | [**id\_s\_prop**](#variable-id_s_prop)  <br> |
|  [**dp\_tlm\_event\_t**](structdp__tlm__event__t.md) | [**steer**](#variable-steer)  <br> |
|  [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**steer\_ctx**](#variable-steer_ctx)  <br> |












































## Public Attributes Documentation




### variable ctx 

```C++
dp_tlm_t* dp_dll_tlm_t::ctx;
```



NULL = detached 
 


        

<hr>



### variable epoch 

```C++
dp_tlm_event_t dp_dll_tlm_t::epoch;
```



A code period closed: the epoch set's. 
 


        

<hr>



### variable id\_e 

```C++
int32_t dp_dll_tlm_t::id_e;
```



"&lt;prefix&gt;.e" — E-L discriminator 
 


        

<hr>



### variable id\_early 

```C++
int32_t dp_dll_tlm_t::id_early;
```



"&lt;prefix&gt;.early" — \|E\| / \|P\| of the steer 
 


        

<hr>



### variable id\_late 

```C++
int32_t dp_dll_tlm_t::id_late;
```



"&lt;prefix&gt;.late" — \|L\| / \|P\| of the steer 
 


        

<hr>



### variable id\_lock 

```C++
int32_t dp_dll_tlm_t::id_lock;
```



"&lt;prefix&gt;.lock" — CFAR lock statistic R 
 


        

<hr>



### variable id\_locked 

```C++
int32_t dp_dll_tlm_t::id_locked;
```



"&lt;prefix&gt;.locked" — lockdet decision 0/1 


        

<hr>



### variable id\_nco 

```C++
int32_t dp_dll_tlm_t::id_nco;
```



"&lt;prefix&gt;.nco" — the code NCO's command, the complete loop-filter output (integrator, proportional term and aid) as chips per chip; a held loop's held command 


        

<hr>



### variable id\_opwr 

```C++
int32_t dp_dll_tlm_t::id_opwr;
```



"&lt;prefix&gt;.offset\_pwr" — its offset tap's \|O\|^2, the noise reference's input 
 


        

<hr>



### variable id\_pamp 

```C++
int32_t dp_dll_tlm_t::id_pamp;
```



"&lt;prefix&gt;.prompt\_amp" — the last look's \|P\| 


        

<hr>



### variable id\_rate 

```C++
int32_t dp_dll_tlm_t::id_rate;
```



"&lt;prefix&gt;.rate" — tracked code rate 
 


        

<hr>



### variable id\_s\_aid 

```C++
int32_t dp_dll_tlm_t::id_s_aid;
```



"&lt;prefix&gt;.aid" — the rate aid, a ratio 
 


        

<hr>



### variable id\_s\_ctrl 

```C++
int32_t dp_dll_tlm_t::id_s_ctrl;
```



"&lt;prefix&gt;.ctrl" — the control the steer added to the nominal rate, code periods a sample (aid excluded) 
 


        

<hr>



### variable id\_s\_e 

```C++
int32_t dp_dll_tlm_t::id_s_e;
```



"&lt;prefix&gt;.e" — the steer's discriminator 


        

<hr>



### variable id\_s\_integ 

```C++
int32_t dp_dll_tlm_t::id_s_integ;
```



"&lt;prefix&gt;.integ" — the filter's integrator 


        

<hr>



### variable id\_s\_prop 

```C++
int32_t dp_dll_tlm_t::id_s_prop;
```



"&lt;prefix&gt;.prop" — kp \* e 
 


        

<hr>



### variable steer 

```C++
dp_tlm_event_t dp_dll_tlm_t::steer;
```



The aid steered: the per-steer set's. 
 


        

<hr>



### variable steer\_ctx 

```C++
dp_tlm_t* dp_dll_tlm_t::steer_ctx;
```



NULL = the per-steer set detached 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dll/dll_core.h`

