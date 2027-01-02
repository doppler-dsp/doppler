

# File dp\_live\_async\_dsss.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_live**](dir_a97bb27cfdedd14a0f8ccc2ee38f68fd.md) **>** [**dp\_live\_async\_dsss.h**](dp__live__async__dsss_8h.md)

[Go to the source code of this file](dp__live__async__dsss_8h_source.md)

_The live values of AsyncDsssReceiver and of AsyncDsssPool._ [More...](#detailed-description)

* `#include "doppler/async_dsss_pool/async_dsss_pool_core.h"`
* `#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"`
* `#include "doppler/dp_live/dp_live_core.h"`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_async\_dsss\_pool\_live**](#function-dp_async_dsss_pool_live) (const [**dp\_async\_dsss\_pool\_state\_t**](structdp__async__dsss__pool__state__t.md) \* pool, [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* live) <br>_Set a pool's live values: an item_ `rx.0` _,_`rx.1` _… for each of its receivers, and_`carrier` _for all._ |
|  void | [**dp\_async\_dsss\_receiver\_live**](#function-dp_async_dsss_receiver_live) (const [**dp\_async\_dsss\_receiver\_state\_t**](structdp__async__dsss__receiver__state__t.md) \* rx, [**dp\_live\_t**](dp__live__core_8h.md#typedef-dp_live_t) \* at) <br>_Set a receiver's live values._  |




























## Detailed Description


One call after each push keeps them right in a live view ([**dp\_live/dp\_live\_core.h**](dp__live__core_8h.md)). The receiver and the pool don't know of it.


At every call it reads the C/N0, counts the frames and takes the last one, so those are right in every message, the last one of a program included. It sets the rest when a message is due. To have that right at the very end of the input too, make one due before the last call:  
|name   |what it is    |
|-----|-----|
|`lock`   |`yes` with `locked` up, else the state: `idle`,    |
||`searching`, `refining`, `tracking` or `lost`    |
|`since`   |seconds of signal since that state began    |
|`cn0`, `esn0`   |C/N0 in dB-Hz and Es/N0 in dB while it tracks, the    |
||mean of the readings since the message before    |
|`doppler`   |Hz, while it refines or tracks    |
|`code_phase`   |chips, while it refines or tracks, against a code    |
||at the nominal rate that started at the first    |
||sample: the same for any length of a push    |
|`passed`, `failed`   |frames by their check    |
|`frame.<field>`   |the last good frame, until the receiver no longer    |
||tracks: a field of up to 32 bits is a number, a    |
||longer one a text in hexadecimal    |
|`frame.octets`   |what its length field counts, or its whole length    |
|`frames.total`   |how many frames there were, good and bad    |
|`frames.rows`   |the newest 16 of them, newest first, each with its    |
||`number`, its `check` (`ok`, `bad`, or `null` with    |
||none to make), its `seq` if it has such a field,    |
||and its `bits` in hexadecimal from the marker on    |
|`carrier`   |the nominal carrier it was made for, GHz   |






A value there is none of is sent as `null`. A receiver made without a frame has `null` for `passed`, `failed`, `frame` and `frames`, so a reader can tell it from a program that knows no frames.


A frame that failed is known only when the longest frame would have ended, because it may lie inside a good one. So it can join the list after a frame that was sent later, and takes its place behind that one. Its `seq` is as it came, and may be damaged too. All lists together take half of a message at most: with very many receivers each is shorter. 


    
## Public Functions Documentation




### function dp\_async\_dsss\_pool\_live 

_Set a pool's live values: an item_ `rx.0` _,_`rx.1` _… for each of its receivers, and_`carrier` _for all._
```C++
void dp_async_dsss_pool_live (
    const dp_async_dsss_pool_state_t * pool,
    dp_live_t * live
) 
```



Call it after every push(), and after end(), from the same thread. The `code_phase` of its receivers can be compared: all are at the same sample.




**Parameters:**


* `pool` Must be non-NULL. 
* `live` Must be non-NULL. Never an item. 




        

<hr>



### function dp\_async\_dsss\_receiver\_live 

_Set a receiver's live values._ 
```C++
void dp_async_dsss_receiver_live (
    const dp_async_dsss_receiver_state_t * rx,
    dp_live_t * at
) 
```



Call it after every steps(), and after end(), from the same thread: the frames it reads are those of the last one. It changes nothing in the receiver.




**Parameters:**


* `rx` Must be non-NULL. 
* `at` The live view, or an item of it. Must be non-NULL. 




        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_live/dp_live_async_dsss.h`

