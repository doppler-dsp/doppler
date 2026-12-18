

# File nms\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**nms**](dir_0845f50d1459c2dbcb572f415921742a.md) **>** [**nms\_core.h**](nms__core_8h.md)

[Go to the source code of this file](nms__core_8h_source.md)

_Streaming 1-D non-maximum suppression with a per-sample floor._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct dp\_det\_nms\_state | [**dp\_det\_nms\_state\_t**](#typedef-dp_det_nms_state_t)  <br> |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* | [**dp\_det\_nms\_create**](#function-dp_det_nms_create) (size\_t half\_width, float floor) <br>_Create an NMS object with half-width_ `half_width` _and_`floor` _._ |
|  void | [**dp\_det\_nms\_destroy**](#function-dp_det_nms_destroy) ([**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s) <br>_Free an object. A_ `NULL` _argument is a no-op._ |
|  float | [**dp\_det\_nms\_floor**](#function-dp_det_nms_floor) (const [**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s) <br>_The current floor._  |
|  size\_t | [**dp\_det\_nms\_flush**](#function-dp_det_nms_flush) ([**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s, uint64\_t \* out\_idx, float \* out\_val, size\_t max\_out) <br>_Confirm the trailing centres with no samples to their right._  |
|  size\_t | [**dp\_det\_nms\_flush\_bound**](#function-dp_det_nms_flush_bound) (size\_t half\_width) <br>_The most peaks a_ `flush` _can emit: one for W &gt;= 1, none for W = 0._ |
|  size\_t | [**dp\_det\_nms\_half\_width**](#function-dp_det_nms_half_width) (const [**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s) <br>_The half-width W the object was created with._  |
|  void | [**dp\_det\_nms\_reset**](#function-dp_det_nms_reset) ([**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s) <br>_Restart the stream at absolute index 0, keeping the floor and W._  |
|  void | [**dp\_det\_nms\_set\_floor**](#function-dp_det_nms_set_floor) ([**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s, float floor) <br>_Set the floor, applied to samples that arrive after this call._  |
|  size\_t | [**dp\_det\_nms\_update**](#function-dp_det_nms_update) ([**dp\_det\_nms\_state\_t**](nms__core_8h.md#typedef-dp_det_nms_state_t) \* s, const float \* x, size\_t n, uint64\_t \* out\_idx, float \* out\_val, size\_t max\_out) <br>_Feed_ `n` _samples and emit the peaks they confirm._ |
|  size\_t | [**dp\_det\_nms\_update\_bound**](#function-dp_det_nms_update_bound) (size\_t n, size\_t half\_width) <br>_The most peaks an_ `update` _of_`n` _samples can emit._ |




























## Detailed Description


A sample `c` is a **peak** of a stream when it is above the floor, no NaN lies within `W` samples of it, and it is the first maximum of its neighbourhood: it beats every above-floor sample to its left within `W` and is at least as large as every one to its right. The object emits each peak `W` samples after it arrives, because the right-hand neighbours must be seen before a centre can be confirmed. The full definition, its tie rule and its NaN rule are in docs/design/detection-nms.md, section 2.


The implementation keeps a monotonic deque of above-floor samples, so each sample costs amortised O(1) and the state is 12 \* (2W+1) bytes, fixed at create time. Output is written into caller buffers; a call whose buffer cannot hold its bound is refused with SIZE\_MAX and consumes nothing.


Example  the plateau rule at W = 1 emits the first of two equal maxima:



```C++
dp_det_nms_state_t *s = dp_det_nms_create(1, -INFINITY);
float  x[5] = { 5, 7, 7, 7, 3 };
uint64_t idx[8];
float    val[8];
size_t   n = dp_det_nms_update(s, x, 5, idx, val, 8);
n += dp_det_nms_flush(s, idx + n, val + n, 8 - n);
// n == 1, idx[0] == 1, val[0] == 7
dp_det_nms_destroy(s);
```
 


    
## Public Types Documentation




### typedef dp\_det\_nms\_state\_t 

```C++
typedef struct dp_det_nms_state dp_det_nms_state_t;
```



Opaque streaming NMS state. 


        

<hr>
## Public Functions Documentation




### function dp\_det\_nms\_create 

_Create an NMS object with half-width_ `half_width` _and_`floor` _._
```C++
dp_det_nms_state_t * dp_det_nms_create (
    size_t half_width,
    float floor
) 
```





**Parameters:**


* `half_width` W, the number of samples on each side of a centre that take part in its decision. Zero is valid: every above-floor sample is a peak, with no latency. 
* `floor` Samples at or below this value are never peaks and are not compared. Pass `-INFINITY` for pure NMS. 



**Returns:**

The object, or `NULL` when the deque would not fit in PTRDIFF\_MAX bytes (12 \* (2W+1)), or when storage cannot be allocated. 





        

<hr>



### function dp\_det\_nms\_destroy 

_Free an object. A_ `NULL` _argument is a no-op._
```C++
void dp_det_nms_destroy (
    dp_det_nms_state_t * s
) 
```




<hr>



### function dp\_det\_nms\_floor 

_The current floor._ 
```C++
float dp_det_nms_floor (
    const dp_det_nms_state_t * s
) 
```




<hr>



### function dp\_det\_nms\_flush 

_Confirm the trailing centres with no samples to their right._ 
```C++
size_t dp_det_nms_flush (
    dp_det_nms_state_t * s,
    uint64_t * out_idx,
    float * out_val,
    size_t max_out
) 
```



Decides the last W centres (fewer if the stream is shorter), then leaves the object open: the window is empty, the index keeps running, and samples after the flush have no left neighbours, as at stream start. A second flush emits nothing.




**Parameters:**


* `s` The object. 
* `out_idx` Absolute index of each emitted peak. 
* `out_val` Value of each emitted peak. 
* `max_out` Capacity of `out_idx` and `out_val`. 



**Returns:**

The number of peaks written (at most one for W &gt;= 1, none for W = 0), or `SIZE_MAX` if `max_out` is below that bound. 





        

<hr>



### function dp\_det\_nms\_flush\_bound 

_The most peaks a_ `flush` _can emit: one for W &gt;= 1, none for W = 0._
```C++
size_t dp_det_nms_flush_bound (
    size_t half_width
) 
```




<hr>



### function dp\_det\_nms\_half\_width 

_The half-width W the object was created with._ 
```C++
size_t dp_det_nms_half_width (
    const dp_det_nms_state_t * s
) 
```




<hr>



### function dp\_det\_nms\_reset 

_Restart the stream at absolute index 0, keeping the floor and W._ 
```C++
void dp_det_nms_reset (
    dp_det_nms_state_t * s
) 
```



Clears the window, forgets any NaN, and resets the index counter. 


        

<hr>



### function dp\_det\_nms\_set\_floor 

_Set the floor, applied to samples that arrive after this call._ 
```C++
void dp_det_nms_set_floor (
    dp_det_nms_state_t * s,
    float floor
) 
```



Samples already consumed keep the decision they were given. This is exact: a centre's status depends only on the floor in force for each sample of its window at the time that sample arrived. 


        

<hr>



### function dp\_det\_nms\_update 

_Feed_ `n` _samples and emit the peaks they confirm._
```C++
size_t dp_det_nms_update (
    dp_det_nms_state_t * s,
    const float * x,
    size_t n,
    uint64_t * out_idx,
    float * out_val,
    size_t max_out
) 
```



Each call decides `n` centres (or fewer, while the stream is shorter than W+1), so it emits at most `ceil`(n/(W+1)) peaks. Peaks are written in index order.




**Parameters:**


* `s` The object. 
* `x` `n` samples; read once. 
* `n` Number of samples. 
* `out_idx` Absolute index of each emitted peak. 
* `out_val` Value of each emitted peak. 
* `max_out` Capacity of `out_idx` and `out_val`. 



**Returns:**

The number of peaks written, or `SIZE_MAX` if `max_out` is below `ceil`(n/(W+1)). A refusal consumes nothing and writes nothing; retry with a larger buffer and get the same output. 





        

<hr>



### function dp\_det\_nms\_update\_bound 

_The most peaks an_ `update` _of_`n` _samples can emit._
```C++
size_t dp_det_nms_update_bound (
    size_t n,
    size_t half_width
) 
```



Two peaks are at least W+1 apart, so `ceil`(n/(W+1)). A caller sizing its buffer to this bound can never be refused. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/nms/nms_core.h`

