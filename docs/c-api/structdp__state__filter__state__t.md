

# Struct dp\_state\_filter\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_state\_filter\_state\_t**](structdp__state__filter__state__t.md)



_Third-order tracking-loop filter state (embeddable by value)._ 

* `#include <state_filter_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  double | [**bn**](#variable-bn)  <br> |
|  double | [**g\_avg**](#variable-g_avg)  <br> |
|  double | [**held\_integ**](#variable-held_integ)  <br> |
|  double | [**held\_rate**](#variable-held_rate)  <br> |
|  double | [**held\_w**](#variable-held_w)  <br> |
|  double | [**integ**](#variable-integ)  <br> |
|  double | [**ki**](#variable-ki)  <br> |
|  double | [**kp**](#variable-kp)  <br> |
|  double | [**kr**](#variable-kr)  <br> |
|  double | [**rate**](#variable-rate)  <br> |
|  double | [**rate\_avg**](#variable-rate_avg)  <br> |
|  double | [**t**](#variable-t)  <br> |
|  double | [**t\_avg**](#variable-t_avg)  <br> |
|  double | [**w\_avg**](#variable-w_avg)  <br> |












































## Public Attributes Documentation




### variable bn 

```C++
double dp_state_filter_state_t::bn;
```



loop noise bandwidth, normalized cycles/sample. 
 


        

<hr>



### variable g\_avg 

```C++
double dp_state_filter_state_t::g_avg;
```



weight of a new rate in the average (from t and t\_avg); 1 with no averaging. 
 


        

<hr>



### variable held\_integ 

```C++
double dp_state_filter_state_t::held_integ;
```



the mark's frequency, brought up to this update. 


        

<hr>



### variable held\_rate 

```C++
double dp_state_filter_state_t::held_rate;
```



the mark's rate. 
 


        

<hr>



### variable held\_w 

```C++
double dp_state_filter_state_t::held_w;
```



the mark's `w_avg`, with `held_rate`. 
 


        

<hr>



### variable integ 

```C++
double dp_state_filter_state_t::integ;
```



frequency estimate, control units per update. 
 


        

<hr>



### variable ki 

```C++
double dp_state_filter_state_t::ki;
```



frequency-path gain (from bn, t). 
 


        

<hr>



### variable kp 

```C++
double dp_state_filter_state_t::kp;
```



proportional gain (from bn, t). 
 


        

<hr>



### variable kr 

```C++
double dp_state_filter_state_t::kr;
```



rate-path gain (from bn, t). 
 


        

<hr>



### variable rate 

```C++
double dp_state_filter_state_t::rate;
```



slope of the frequency estimate: control units per update per update (a Doppler rate R in Hz/s at an update period T in seconds is R \* T^2 cycles per update per update). 
 


        

<hr>



### variable rate\_avg 

```C++
double dp_state_filter_state_t::rate_avg;
```



running average of `rate`, what mark() holds. 
 


        

<hr>



### variable t 

```C++
double dp_state_filter_state_t::t;
```



update period in samples. 
 


        

<hr>



### variable t\_avg 

```C++
double dp_state_filter_state_t::t_avg;
```



averaging time in samples; 0 is no averaging. 
 


        

<hr>



### variable w\_avg 

```C++
double dp_state_filter_state_t::w_avg;
```



the average's present weight: 1, 1/2, 1/3, ... from its start, down to `g_avg`, where it stays. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/state_filter/state_filter_core.h`

