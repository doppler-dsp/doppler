

# Struct dp\_lock\_report\_t



[**ClassList**](annotated.md) **>** [**dp\_lock\_report\_t**](structdp__lock__report__t.md)



_What a set of counts gives, for one flag or for several._ [More...](#detailed-description)

* `#include <lock_combine_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  size\_t | [**bad**](#variable-bad)  <br> |
|  double | [**declare\_chance**](#variable-declare_chance)  <br> |
|  double | [**declare\_gap**](#variable-declare_gap)  <br> |
|  double | [**declare\_time**](#variable-declare_time)  <br> |
|  double | [**drop\_chance**](#variable-drop_chance)  <br> |
|  double | [**drop\_gap**](#variable-drop_gap)  <br> |
|  double | [**loss\_time**](#variable-loss_time)  <br> |
|  int | [**status**](#variable-status)  <br> |












































## Detailed Description


The drop figures count only time on a good signal, and the declare figures only time on noise.


With one flag every figure is that flag's own. With several, the drop figures are for independent flags, which drop the answer most often. The declare figures are bounds that hold however the flags are related: the chance is at most `declare_chance` and the gap at least `declare_gap`.


The two times assume the thresholds are level (`up_thresh` equal to `down_thresh`). A flag with a gap between them is slower than this both to report a loss and to declare, because a value in the gap counts as neither. 


    
## Public Attributes Documentation




### variable bad 

```C++
size_t dp_lock_report_t::bad;
```



On refusal, the flag at fault; the flag count when it is another argument. 
 


        

<hr>



### variable declare\_chance 

```C++
double dp_lock_report_t::declare_chance;
```



Chance of a false declare in the span. 
 


        

<hr>



### variable declare\_gap 

```C++
double dp_lock_report_t::declare_gap;
```



Average seconds between false declares. 
 


        

<hr>



### variable declare\_time 

```C++
double dp_lock_report_t::declare_time;
```



Average seconds for the slowest flag to declare on a good signal. The answer itself takes longer: it waits for whichever flag is last. 
 


        

<hr>



### variable drop\_chance 

```C++
double dp_lock_report_t::drop_chance;
```



Chance of a false drop in the span. 
 


        

<hr>



### variable drop\_gap 

```C++
double dp_lock_report_t::drop_gap;
```



Average seconds between false drops. 
 


        

<hr>



### variable loss\_time 

```C++
double dp_lock_report_t::loss_time;
```



Average seconds until a vanished signal is reported: the first flag to fall. 
 


        

<hr>



### variable status 

```C++
int dp_lock_report_t::status;
```



DP\_OK, or DP\_ERR\_INVALID with all else but `bad` zero. 
 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/lock_combine/lock_combine_core.h`

