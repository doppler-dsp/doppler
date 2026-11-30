

# Struct dp\_rc\_pre\_t



[**ClassList**](annotated.md) **>** [**dp\_rc\_pre\_t**](structdp__rc__pre__t.md)



_The stages ahead of a matched converter's bank as one filter at its input rate: output_ `q` _of the last of them is_`sum_j g[j] x[a q + b - j]` _._

* `#include <RateConverter_private.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int64\_t | [**a**](#variable-a)  <br> |
|  int64\_t | [**b**](#variable-b)  <br> |
|  double \* | [**g**](#variable-g)  <br> |
|  size\_t | [**len**](#variable-len)  <br> |












































## Public Attributes Documentation




### variable a 

```C++
int64_t dp_rc_pre_t::a;
```



the stages' decimation: output q reads input a q + b 


        

<hr>



### variable b 

```C++
int64_t dp_rc_pre_t::b;
```



the offset of output q's newest input 


        

<hr>



### variable g 

```C++
double* dp_rc_pre_t::g;
```



the response, `len` taps; owned by its holder 


        

<hr>



### variable len 

```C++
size_t dp_rc_pre_t::len;
```



taps in `g` 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/RateConverter/RateConverter_private.h`

