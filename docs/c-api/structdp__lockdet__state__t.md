

# Struct dp\_lockdet\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_lockdet\_state\_t**](structdp__lockdet__state__t.md)



_Lock-detector state (embeddable by value; pointer-free POD)._ 

* `#include <lockdet_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**cnt**](#variable-cnt)  <br> |
|  double | [**down\_thresh**](#variable-down_thresh)  <br> |
|  double | [**interval**](#variable-interval)  <br> |
|  int | [**locked**](#variable-locked)  <br> |
|  uint32\_t | [**n\_down**](#variable-n_down)  <br> |
|  uint32\_t | [**n\_up**](#variable-n_up)  <br> |
|  double | [**p\_false**](#variable-p_false)  <br> |
|  double | [**p\_miss**](#variable-p_miss)  <br> |
|  double | [**up\_thresh**](#variable-up_thresh)  <br> |












































## Public Attributes Documentation




### variable cnt 

```C++
uint32_t dp_lockdet_state_t::cnt;
```



running consecutive-look verify counter. 
 


        

<hr>



### variable down\_thresh 

```C++
double dp_lockdet_state_t::down_thresh;
```



drop side: miss when metric &lt; down\_thresh. 
 


        

<hr>



### variable interval 

```C++
double dp_lockdet_state_t::interval;
```



samples between checks; 0 = not stated. 
 


        

<hr>



### variable locked 

```C++
int dp_lockdet_state_t::locked;
```



current decision (1 = locked). 
 


        

<hr>



### variable n\_down 

```C++
uint32_t dp_lockdet_state_t::n_down;
```



consecutive misses required to drop (&gt;= 1). 
 


        

<hr>



### variable n\_up 

```C++
uint32_t dp_lockdet_state_t::n_up;
```



consecutive hits required to declare (&gt;= 1). 


        

<hr>



### variable p\_false 

```C++
double dp_lockdet_state_t::p_false;
```



chance a check passes, on noise. 
 


        

<hr>



### variable p\_miss 

```C++
double dp_lockdet_state_t::p_miss;
```



chance a check misses, signal present. 
 


        

<hr>



### variable up\_thresh 

```C++
double dp_lockdet_state_t::up_thresh;
```



declare side: hit when metric &gt; up\_thresh. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lockdet/lockdet_core.h`

