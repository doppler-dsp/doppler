

# Struct dp\_tlm\_count



[**ClassList**](annotated.md) **>** [**dp\_tlm\_count**](structdp__tlm__count.md)



_An attached object's sample count, numbered as its caller numbers it._ [More...](#detailed-description)

* `#include <dp_tlm_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**lost**](#variable-lost)  <br> |
|  size\_t | [**n**](#variable-n)  <br> |
|  char | [**name**](#variable-name)  <br> |
|  [**dp\_tlm\_count\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_count_t) \* | [**next**](#variable-next)  <br> |
|  uint64\_t | [**seen**](#variable-seen)  <br> |
|  [**dp\_tlm\_span\_t**](structdp__tlm__span__t.md) | [**span**](#variable-span)  <br> |
|  int64\_t | [**taken**](#variable-taken)  <br> |
|  const [**dp\_tlm\_t**](dp__tlm__core_8h.md#typedef-dp_tlm_t) \* | [**tlm**](#variable-tlm)  <br> |












































## Detailed Description


Owned by the context, so an object nobody watches holds one NULL pointer. Read-only outside dp\_tlm\_core.c and [**dp\_tlm\_count\_take()**](dp__tlm__core_8h.md#function-dp_tlm_count_take). 


    
## Public Attributes Documentation




### variable lost 

```C++
int dp_tlm_count::lost;
```



Non-zero once a stretch was forgotten. 
 


        

<hr>



### variable n 

```C++
size_t dp_tlm_count::n;
```



Stretches kept. 
 


        

<hr>



### variable name 

```C++
char dp_tlm_count::name[DP_TLM_NAME_MAX];
```



The object's prefix. 
 


        

<hr>



### variable next 

```C++
dp_tlm_count_t* dp_tlm_count::next;
```



The context's next count. 
 


        

<hr>



### variable seen 

```C++
uint64_t dp_tlm_count::seen;
```



[**dp\_tlm\_t.stamps**](structdp__tlm.md#variable-stamps) as of the last block. 
 


        

<hr>



### variable span 

```C++
dp_tlm_span_t dp_tlm_count::span[DP_TLM_COUNT_SPANS];
```



Stretches, oldest first. 


        

<hr>



### variable taken 

```C++
int64_t dp_tlm_count::taken;
```



Samples the object has taken. 
 


        

<hr>



### variable tlm 

```C++
const dp_tlm_t* dp_tlm_count::tlm;
```



The context it belongs to. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_tlm/dp_tlm_core.h`

