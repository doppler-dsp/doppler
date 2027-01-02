

# Struct dp\_interrupt\_shared\_t



[**ClassList**](annotated.md) **>** [**dp\_interrupt\_shared\_t**](structdp__interrupt__shared__t.md)



_The state one process shares: the flag, the wait slice, the host._ [More...](#detailed-description)

* `#include <dp_interrupt_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  atomic\_int | [**flag**](#variable-flag)  <br> |
|  [**dp\_interrupt\_host\_fn**](dp__interrupt__private_8h.md#typedef-dp_interrupt_host_fn) | [**host**](#variable-host)  <br> |
|  unsigned | [**latency\_ms**](#variable-latency_ms)  <br> |












































## Detailed Description


The flag is an atomic, because a signal handler or [**dp\_interrupt()**](dp__interrupt_8h.md#function-dp_interrupt) on any thread writes it while waits on other threads read it. A `volatile sig_atomic_t` keeps a handler's write from tearing, but a read in one thread and a write in another are still a data race (#1027).


Its shape is here, and not in [**dp\_interrupt.h**](dp__interrupt_8h.md), for doppler's own parts. 


    
## Public Attributes Documentation




### variable flag 

```C++
atomic_int dp_interrupt_shared_t::flag;
```



STOP\_\* while a stop is pending, else 0. 


        

<hr>



### variable host 

```C++
dp_interrupt_host_fn dp_interrupt_shared_t::host;
```



The host's question, or NULL. Written once, at import, before any wait can run; it is here so that one module installs it for all. 


        

<hr>



### variable latency\_ms 

```C++
unsigned dp_interrupt_shared_t::latency_ms;
```



The wait slice, in milliseconds. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_interrupt_private.h`

