

# Struct dp\_lock\_budget\_t



[**ClassList**](annotated.md) **>** [**dp\_lock\_budget\_t**](structdp__lock__budget__t.md)



_What the caller will accept. A field of 0 takes its default, so_ `{ .drop = 1e-4 }` _changes one thing._

* `#include <lock_combine_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**declare**](#variable-declare)  <br> |
|  double | [**drop**](#variable-drop)  <br> |
|  double | [**span**](#variable-span)  <br> |












































## Public Attributes Documentation




### variable declare 

```C++
double dp_lock_budget_t::declare;
```



Chance any one flag declares, on noise. 
 


        

<hr>



### variable drop 

```C++
double dp_lock_budget_t::drop;
```



Chance the answer drops, on a good signal. 
 


        

<hr>



### variable span 

```C++
double dp_lock_budget_t::span;
```



Seconds the two chances are over. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lock_combine/lock_combine_core.h`

