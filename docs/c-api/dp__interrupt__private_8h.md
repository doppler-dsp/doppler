

# File dp\_interrupt\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_interrupt\_private.h**](dp__interrupt__private_8h.md)

[Go to the source code of this file](dp__interrupt__private_8h_source.md)

_How a host language joins doppler's waits. INTERNAL._ [More...](#detailed-description)


















## Public Types

| Type | Name |
| ---: | :--- |
| enum  | [**dp\_interrupt\_ask\_t**](#enum-dp_interrupt_ask_t)  <br>_Why the host is asked._  |
| typedef int(\* | [**dp\_interrupt\_host\_fn**](#typedef-dp_interrupt_host_fn)  <br>_Asks the host about the wait on this thread._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_interrupt\_ends\_calls**](#function-dp_interrupt_ends_calls) (void) <br>_From now on a stop ends the system call it interrupts, with EINTR._  |
|  int | [**dp\_interrupt\_raised**](#function-dp_interrupt_raised) (void) <br>_Whether the host will raise for this stop when the call returns._  |
|  void | [**dp\_interrupt\_set\_host**](#function-dp_interrupt_set_host) ([**dp\_interrupt\_host\_fn**](dp__interrupt__private_8h.md#typedef-dp_interrupt_host_fn) fn) <br>_Install the host's question. Call it at import, before any wait can run._  |




























## Detailed Description


Installed once, by the Python module that owns the interrupt state (doppler.interrupt), and shared with every other module through that state. A C program installs nothing. 


    
## Public Types Documentation




### enum dp\_interrupt\_ask\_t 

_Why the host is asked._ 
```C++
enum dp_interrupt_ask_t {
    DP_INTERRUPT_WAITING,
    DP_INTERRUPT_SPINNING,
    DP_INTERRUPT_SIGNALLED,
    DP_INTERRUPT_RAISED
};
```




<hr>



### typedef dp\_interrupt\_host\_fn 

_Asks the host about the wait on this thread._ 
```C++
typedef int(* dp_interrupt_host_fn) (dp_interrupt_ask_t ask);
```





**Parameters:**


* `ask` The question. 



**Returns:**

1 to end the wait, 0 to go on; for DP\_INTERRUPT\_SIGNALLED, 1 when this is the thread that runs the host's handlers. 





        

<hr>
## Public Functions Documentation




### function dp\_interrupt\_ends\_calls 

_From now on a stop ends the system call it interrupts, with EINTR._ 
```C++
void dp_interrupt_ends_calls (
    void
) 
```



Doppler's handlers let such a call go on (`SA_RESTART`). For a write that has to block that would be a wait without end. It holds until [**dp\_restore\_signal()**](dp__interrupt_8h.md#function-dp_restore_signal), for the handlers that [**dp\_interrupt\_on\_signal()**](dp__interrupt_8h.md#function-dp_interrupt_on_signal) has installed by now. 


        

<hr>



### function dp\_interrupt\_raised 

_Whether the host will raise for this stop when the call returns._ 
```C++
int dp_interrupt_raised (
    void
) 
```



For a wait that a stop ended with something lost.




**Returns:**

1 if the host raises, so that the caller is told without the wait's help; 0 if not, which is always so in a C program. 





        

<hr>



### function dp\_interrupt\_set\_host 

_Install the host's question. Call it at import, before any wait can run._ 
```C++
void dp_interrupt_set_host (
    dp_interrupt_host_fn fn
) 
```





**Parameters:**


* `fn` The question, or NULL for none. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_interrupt_private.h`

