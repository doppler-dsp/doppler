

# Struct dp\_fft2d\_state\_t



[**ClassList**](annotated.md) **>** [**dp\_fft2d\_state\_t**](structdp__fft2d__state__t.md)



_2-D FFT engine state: a row and a column 1-D engine plus scratch._ [More...](#detailed-description)

* `#include <fft2d_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  [**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* | [**col**](#variable-col)  <br> |
|  size\_t | [**nx**](#variable-nx)  <br> |
|  size\_t | [**ny**](#variable-ny)  <br> |
|  [**dp\_fft\_state\_t**](fft__core_8h.md#typedef-dp_fft_state_t) \* | [**row**](#variable-row)  <br> |
|  int | [**sign**](#variable-sign)  <br> |
|  int | [**threads**](#variable-threads)  <br> |
|  double \_Complex \* | [**work**](#variable-work)  <br> |
|  double \_Complex \* | [**work\_trunc**](#variable-work_trunc)  <br> |












































## Detailed Description


Every field is set by [**dp\_fft2d\_create()**](fft2d__core_8h.md#function-dp_fft2d_create) and immutable afterward, except the lazily allocated `work` and `work_trunc`. Allocate with [**dp\_fft2d\_create()**](fft2d__core_8h.md#function-dp_fft2d_create); free with [**dp\_fft2d\_destroy()**](fft2d__core_8h.md#function-dp_fft2d_destroy). 


    
## Public Attributes Documentation




### variable col 

```C++
dp_fft_state_t* dp_fft2d_state_t::col;
```



Length-ny engine for the column pass. 


        

<hr>



### variable nx 

```C++
size_t dp_fft2d_state_t::nx;
```



Column count. 
 


        

<hr>



### variable ny 

```C++
size_t dp_fft2d_state_t::ny;
```



Row count. 
 


        

<hr>



### variable row 

```C++
dp_fft_state_t* dp_fft2d_state_t::row;
```



Length-nx engine for the row pass. 
 


        

<hr>



### variable sign 

```C++
int dp_fft2d_state_t::sign;
```



-1 forward, +1 inverse. 


        

<hr>



### variable threads 

```C++
int dp_fft2d_state_t::threads;
```



Workers each pass can split across, the calling thread included: `nthreads` as granted to the smaller of the two 1-D engines. Fewer than asked only when a worker's plans could not be built. 


        

<hr>



### variable work 

```C++
double _Complex* dp_fft2d_state_t::work;
```



The grid between the two passes: the row pass writes it and the column pass reads it, because dp\_fft\_execute\_many\_\*() never writes over its own input. Sized for the widest element (CF64) so one buffer serves both types, and allocated by the first execute. 


        

<hr>



### variable work\_trunc 

```C++
double _Complex* dp_fft2d_state_t::work_trunc;
```



Scratch for a short `out`: a truncating call runs the column pass into it and copies the prefix. Allocated lazily  max\_out is ny\*nx on every sized call, which is everything the Python binding does. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/fft2d/fft2d_core.h`

