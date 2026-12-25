

# Struct dp\_fft\_state



[**ClassList**](annotated.md) **>** [**dp\_fft\_state**](structdp__fft__state.md)



_FFT engine state: two fixed-length pocketfft plans (CF64, CF32) plus a lazily allocated truncation scratch._ [More...](#detailed-description)

* `#include <fft_core.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**last\_alone**](#variable-last_alone)  <br> |
|  size\_t | [**last\_shares**](#variable-last_shares)  <br> |
|  unsigned | [**many\_alone**](#variable-many_alone)  <br> |
|  size\_t | [**many\_bytes**](#variable-many_bytes)  <br> |
|  size\_t | [**many\_es**](#variable-many_es)  <br> |
|  size\_t | [**many\_gather**](#variable-many_gather)  <br> |
|  size\_t | [**many\_hi**](#variable-many_hi)  <br> |
|  void \* | [**many\_in**](#variable-many_in)  <br> |
|  void \* | [**many\_out**](#variable-many_out)  <br> |
|  size\_t | [**n**](#variable-n)  <br> |
|  dp\_pocketfft\_plan \* | [**plan\_f32**](#variable-plan_f32)  <br> |
|  dp\_pocketfft\_plan \* | [**plan\_f64**](#variable-plan_f64)  <br> |
|  [**dp\_pool\_t**](dp__parallel_8h.md#typedef-dp_pool_t) \* | [**pool**](#variable-pool)  <br> |
|  int | [**sign**](#variable-sign)  <br> |
|  struct [**dp\_fft\_state**](structdp__fft__state.md) \*\* | [**sub**](#variable-sub)  <br> |
|  int | [**threads**](#variable-threads)  <br> |
|  double \_Complex \* | [**work\_trunc**](#variable-work_trunc)  <br> |












































## Detailed Description


Every field but `work_trunc` and the `many_` scratch is config set at [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create); the scratch is allocated by the first call that needs it and holds nothing between calls. Allocate with [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create). 


    
## Public Attributes Documentation




### variable last\_alone 

```C++
int dp_fft_state::last_alone;
```



Internal, not part of the API: 1 when the last accepted [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) / \_cf64() call decided to run its sequences one at a time (many\_alone), else 0, an empty batch included. It records the decision, not how the call then ran; that one at a time is a batch of one per column is held by the bytes and the bench rows. Like `last_shares`, it exists for the test that pins the decision and for diagnosis. It fills the padding after `threads`, so no field moves (#3788). 


        

<hr>



### variable last\_shares 

```C++
size_t dp_fft_state::last_shares;
```



Internal, not part of the API: the shares the last accepted [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) / \_cf64() call ran in, 1 when it ran on the caller alone (an empty batch included), 0 before any. It exists for the test that pins the split decision and for diagnosis; `threads` is what was granted, this is what a call used, never more than `threads`. 


        

<hr>



### variable many\_alone 

```C++
unsigned dp_fft_state::many_alone;
```



Internal, not part of the API: a CF32 batch of at most this many packed adjacent sequences runs one sequence at a time ([**fft\_private.h**](fft__private_8h.md), DP\_FFT\_MANY\_ALONE). Set from there by [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create); the error bound holds at any value, so a test or a bench may overwrite it. A column count below DP\_FFT\_MANY\_LANES (a static assert holds the constant there), so an unsigned int is wide enough, and it fills the padding after `sign`, so the struct keeps its size. Grown by a size\_t at the end, it cost CF64 column batches 1 to 2.5% on x86-64 (#3788). 


        

<hr>



### variable many\_bytes 

```C++
size_t dp_fft_state::many_bytes;
```



bytes in each buffer 
 


        

<hr>



### variable many\_es 

```C++
size_t dp_fft_state::many_es;
```



element size many\_hi counts in 
 


        

<hr>



### variable many\_gather 

```C++
size_t dp_fft_state::many_gather;
```



Internal, not part of the API: sequences gathered side by side, for a CF32 (8 B) element (a CF64 call uses half). Set from [**fft\_private.h**](fft__private_8h.md) by [**dp\_fft\_create()**](fft__core_8h.md#function-dp_fft_create); the error bound holds at any value, so a test or a bench may overwrite it. 


        

<hr>



### variable many\_hi 

```C++
size_t dp_fft_state::many_hi;
```



elements per column possibly non-zero 


        

<hr>



### variable many\_in 

```C++
void* dp_fft_state::many_in;
```



Internal: [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32)/\_cf64() scratch, the gather buffer (sequences zero-padded to n, side by side) and, for a strided `out`, the transformed buffer scattered from (not for CF64 lanes, which scatter from the gather itself). Both are allocated by the first call that needs them and hold nothing between calls but zeros past many\_hi. gather buffer, many\_bytes long 
 


        

<hr>



### variable many\_out 

```C++
void* dp_fft_state::many_out;
```



scatter buffer, many\_bytes long 
 


        

<hr>



### variable n 

```C++
size_t dp_fft_state::n;
```



Transform length (samples). 


        

<hr>



### variable plan\_f32 

```C++
dp_pocketfft_plan* dp_fft_state::plan_f32;
```



CF32 1-D plan. 


        

<hr>



### variable plan\_f64 

```C++
dp_pocketfft_plan* dp_fft_state::plan_f64;
```



CF64 1-D plan. 


        

<hr>



### variable pool 

```C++
dp_pool_t* dp_fft_state::pool;
```



Internal: the persistent helpers ([**dp\_parallel.h**](dp__parallel_8h.md)); NULL when `threads` is 1. 


        

<hr>



### variable sign 

```C++
int dp_fft_state::sign;
```



-1 forward, +1 inverse. 
 


        

<hr>



### variable sub 

```C++
struct dp_fft_state** dp_fft_state::sub;
```



Internal: one engine per helper, `threads` - 1 of them, each with its own plans and gather scratch (a plan writes per-call buffers, so two threads can never share one). Worker 0 is this state. 


        

<hr>



### variable threads 

```C++
int dp_fft_state::threads;
```



Workers [**dp\_fft\_execute\_many\_cf32()**](fft__core_8h.md#function-dp_fft_execute_many_cf32) / \_cf64() can split a batch across, the calling thread included: `nthreads` as granted at create. Fewer than asked only when a worker's plans could not be built; 1 means every call runs on the caller. 


        

<hr>



### variable work\_trunc 

```C++
double _Complex* dp_fft_state::work_trunc;
```



Scratch for a short `out`. A pocketfft plan is fixed at n and writes all n bins, so it cannot be pointed at a smaller buffer; a truncating call transforms here and copies the prefix. Sized for the widest element (CF64) so one buffer serves both plans. Allocated lazily  max\_out is n on every sized call, which is everything the Python binding and every in-tree caller does. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/fft/fft_core.h`

