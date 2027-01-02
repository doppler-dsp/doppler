

# Struct dp\_tlm\_enable\_t



[**ClassList**](annotated.md) **>** [**dp\_tlm\_enable\_t**](structdp__tlm__enable__t.md)



_One enable: its latest event, and the count of its object's input._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint64\_t | [**due**](#variable-due)  <br> |
|  uint64\_t | [**events**](#variable-events)  <br> |
|  uint64\_t | [**first**](#variable-first)  <br> |
|  const uint64\_t \* | [**map**](#variable-map)  <br> |
|  uint64\_t | [**n**](#variable-n)  <br> |
|  char | [**name**](#variable-name)  <br> |
|  uint64\_t | [**next**](#variable-next)  <br> |
|  uint64\_t | [**number**](#variable-number)  <br> |
|  const uint64\_t \* | [**place**](#variable-place)  <br> |
|  uint64\_t | [**seen**](#variable-seen)  <br> |
|  int | [**states**](#variable-states)  <br> |
|  uint64\_t | [**step**](#variable-step)  <br> |












































## Detailed Description


All but the name is producer-owned (hot path). 


    
## Public Attributes Documentation




### variable due 

```C++
uint64_t dp_tlm_enable_t::due;
```



[**dp\_tlm\_event\_due()**](dp__tlm__core_8h.md#function-dp_tlm_event_due)'s: no probe wants an event before this sample. 
 


        

<hr>



### variable events 

```C++
uint64_t dp_tlm_enable_t::events;
```



Events latched since the last restart; 0 until the first, and its probes then report at the block's index. 
 


        

<hr>



### variable first 

```C++
uint64_t dp_tlm_enable_t::first;
```



Input sample the object's latest block began at. 
 


        

<hr>



### variable map 

```C++
const uint64_t* dp_tlm_enable_t::map;
```



The block's: each input's sample, in order; NULL: at first + i. 
 


        

<hr>



### variable n 

```C++
uint64_t dp_tlm_enable_t::n;
```



The latest event's sample. 
 


        

<hr>



### variable name 

```C++
char dp_tlm_enable_t::name[DP_TLM_NAME_MAX];
```



e.g. "rx.epoch". 
 


        

<hr>



### variable next 

```C++
uint64_t dp_tlm_enable_t::next;
```



The one after those the object has taken. 
 


        

<hr>



### variable number 

```C++
uint64_t dp_tlm_enable_t::number;
```



The latest event's number; the first is 0. 
 


        

<hr>



### variable place 

```C++
const uint64_t* dp_tlm_enable_t::place;
```



[**dp\_tlm\_event\_block()**](dp__tlm__core_8h.md#function-dp_tlm_event_block)'s, for the next block. 


        

<hr>



### variable seen 

```C++
uint64_t dp_tlm_enable_t::seen;
```



[**dp\_tlm\_t.stamps**](structdp__tlm.md#variable-stamps) as of that block. 
 


        

<hr>



### variable states 

```C++
int dp_tlm_enable_t::states;
```



A probe on change reports on it: known with `step`. 


        

<hr>



### variable step 

```C++
uint64_t dp_tlm_enable_t::step;
```



Input samples a multiple of which makes one due: 1, every event; UINT64\_MAX, none; 0, to be worked out. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

