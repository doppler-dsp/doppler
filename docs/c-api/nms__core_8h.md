

# File nms\_core.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**nms**](dir_0845f50d1459c2dbcb572f415921742a.md) **>** [**nms\_core.h**](nms__core_8h.md)

[Go to the source code of this file](nms__core_8h_source.md)

_Streaming 1-D non-maximum suppression with a per-sample floor._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`
* `#include "doppler/dp_state.h"`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct dp\_nms\_state | [**dp\_nms\_state\_t**](#typedef-dp_nms_state_t)  <br> |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* | [**dp\_nms\_create**](#function-dp_nms_create) (size\_t half\_width, float floor) <br>_Create an NMS object with half-width_ `half_width` _and_`floor` _._ |
|  void | [**dp\_nms\_destroy**](#function-dp_nms_destroy) ([**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s) <br>_Free an object. A_ `NULL` _argument is a no-op._ |
|  size\_t | [**dp\_nms\_flush**](#function-dp_nms_flush) ([**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s, uint64\_t \* out\_idx, float \* out\_val, size\_t max\_out) <br>_Confirm the trailing centres with no samples to their right._  |
|  size\_t | [**dp\_nms\_flush\_max\_out**](#function-dp_nms_flush_max_out) (const [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s) <br>_The most peaks a_ `flush` _can emit: one for W &gt;= 1, none for W = 0._ |
|  float | [**dp\_nms\_get\_floor**](#function-dp_nms_get_floor) (const [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s) <br>_The current floor._  |
|  size\_t | [**dp\_nms\_get\_half\_width**](#function-dp_nms_get_half_width) (const [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s) <br>_The half-width W the object was created with._  |
|  void | [**dp\_nms\_get\_state**](#function-dp_nms_get_state) (const [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s, void \* blob) <br>_Write the object's state into_ `blob` _, which must hold dp\_nms\_state\_bytes(s) bytes._ |
|  void | [**dp\_nms\_reset**](#function-dp_nms_reset) ([**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s) <br>_Restart the stream at absolute index 0, keeping the floor and W._  |
|  void | [**dp\_nms\_set\_floor**](#function-dp_nms_set_floor) ([**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s, float floor) <br>_Set the floor, applied to samples that arrive after this call._  |
|  int | [**dp\_nms\_set\_state**](#function-dp_nms_set_state) ([**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s, const void \* blob) <br>_Restore the object from_ `blob` _, a blob from_[_**dp\_nms\_get\_state()**_](nms__core_8h.md#function-dp_nms_get_state) _of an object with the same W._ |
|  size\_t | [**dp\_nms\_state\_bytes**](#function-dp_nms_state_bytes) (const [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s) <br>_The size of the state blob for this object's current contents._  |
|  size\_t | [**dp\_nms\_update**](#function-dp_nms_update) ([**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s, const float \* x, size\_t n, uint64\_t \* out\_idx, float \* out\_val, size\_t max\_out) <br>_Feed_ `n` _samples and emit the peaks they confirm._ |
|  size\_t | [**dp\_nms\_update\_max\_out**](#function-dp_nms_update_max_out) (const [**dp\_nms\_state\_t**](nms__core_8h.md#typedef-dp_nms_state_t) \* s, size\_t n\_in) <br>_The most peaks an_ `update` _of_`n_in` _samples can emit._ |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**NMS\_STATE\_MAGIC**](nms__core_8h.md#define-nms_state_magic)  `[**DP\_FOURCC**](dp__state_8h.md#define-dp_fourcc) ('N', 'M', 'S', '\_')`<br> |
| define  | [**NMS\_STATE\_VERSION**](nms__core_8h.md#define-nms_state_version)  `1u`<br> |

## Detailed Description


A sample `c` is a **peak** of a stream when it is above the floor, no NaN lies within `W` samples of it, and it is the first maximum of its neighbourhood: it beats every above-floor sample to its left within `W` and is at least as large as every one to its right. The object emits each peak `W` samples after it arrives, because the right-hand neighbours must be seen before a centre can be confirmed. The full definition, its tie rule and its NaN rule are in docs/design/detection-nms.md, section 2.


The implementation keeps a monotonic deque of above-floor samples, so each sample costs amortised O(1) and the state is 12 \* (2W+1) bytes, fixed at create time. Output is written into caller buffers; a call whose buffer cannot hold its bound is refused with SIZE\_MAX and consumes nothing.


Example  the plateau rule at W = 1 emits the first of two equal maxima:



```C++
dp_nms_state_t *s = dp_nms_create(1, -INFINITY);
float  x[5] = { 5, 7, 7, 7, 3 };
uint64_t idx[8];
float    val[8];
size_t   n = dp_nms_update(s, x, 5, idx, val, 8);
n += dp_nms_flush(s, idx + n, val + n, 8 - n);
// n == 1, idx[0] == 1, val[0] == 7
dp_nms_destroy(s);
```
 


    
## Public Types Documentation




### typedef dp\_nms\_state\_t 

```C++
typedef struct dp_nms_state dp_nms_state_t;
```



Opaque streaming NMS state. 


        

<hr>
## Public Functions Documentation




### function dp\_nms\_create 

_Create an NMS object with half-width_ `half_width` _and_`floor` _._
```C++
dp_nms_state_t * dp_nms_create (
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



### function dp\_nms\_destroy 

_Free an object. A_ `NULL` _argument is a no-op._
```C++
void dp_nms_destroy (
    dp_nms_state_t * s
) 
```




<hr>



### function dp\_nms\_flush 

_Confirm the trailing centres with no samples to their right._ 
```C++
size_t dp_nms_flush (
    dp_nms_state_t * s,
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

The peaks are written to `out_idx` and `out_val`, at most one for W &gt;= 1 and none for W = 0. The return value is their count, or `SIZE_MAX` if `max_out` is below that bound. 





        

<hr>



### function dp\_nms\_flush\_max\_out 

_The most peaks a_ `flush` _can emit: one for W &gt;= 1, none for W = 0._
```C++
size_t dp_nms_flush_max_out (
    const dp_nms_state_t * s
) 
```



Size the flush output buffers with this, as for `dp_nms_update_max_out`. 


        

<hr>



### function dp\_nms\_get\_floor 

_The current floor._ 
```C++
float dp_nms_get_floor (
    const dp_nms_state_t * s
) 
```




<hr>



### function dp\_nms\_get\_half\_width 

_The half-width W the object was created with._ 
```C++
size_t dp_nms_get_half_width (
    const dp_nms_state_t * s
) 
```




<hr>



### function dp\_nms\_get\_state 

_Write the object's state into_ `blob` _, which must hold dp\_nms\_state\_bytes(s) bytes._
```C++
void dp_nms_get_state (
    const dp_nms_state_t * s,
    void * blob
) 
```



A stream split anywhere, saved here and restored into a new object with [**dp\_nms\_set\_state()**](nms__core_8h.md#function-dp_nms_set_state), emits the same peaks as the unsplit stream. 


        

<hr>



### function dp\_nms\_reset 

_Restart the stream at absolute index 0, keeping the floor and W._ 
```C++
void dp_nms_reset (
    dp_nms_state_t * s
) 
```



Clears the window, forgets any NaN, and resets the index counter.


### Examples




> 
> 
> nms = NMS(half\_width=1, floor=4.0) idx, val = nms.update((1.0, 9.0, 1.0)) idx.item(0) 


1 
> 
> 
> nms.reset() idx, val = nms.update((1.0, 9.0, 1.0)) idx.item(0) 


1 



        

<hr>



### function dp\_nms\_set\_floor 

_Set the floor, applied to samples that arrive after this call._ 
```C++
void dp_nms_set_floor (
    dp_nms_state_t * s,
    float floor
) 
```



Samples already consumed keep the decision they were given. This is exact: a centre's status depends only on the floor in force for each sample of its window at the time that sample arrived. 


        

<hr>



### function dp\_nms\_set\_state 

_Restore the object from_ `blob` _, a blob from_[_**dp\_nms\_get\_state()**_](nms__core_8h.md#function-dp_nms_get_state) _of an object with the same W._
```C++
int dp_nms_set_state (
    dp_nms_state_t * s,
    const void * blob
) 
```



Every field is checked before any is written: the magic, version and endian, the entry count against the object's capacity and the header's size, the W, the window counters, the entries' order, values and window, and the NaN record. A blob that fails any check returns `DP_ERR_INVALID` and leaves the object as it was.




**Returns:**

`DP_OK`, or `DP_ERR_INVALID`. 





        

<hr>



### function dp\_nms\_state\_bytes 

_The size of the state blob for this object's current contents._ 
```C++
size_t dp_nms_state_bytes (
    const dp_nms_state_t * s
) 
```



The blob is the standard header, then W and the floor, then the live deque entries front to back (index and value), then the window counters and the NaN record. Its length depends on how many entries the deque holds, so ask again after each call; the ring position is not stored, because a restored deque starts at slot 0.


The floor is in the blob because set\_floor() changes what the next sample means; W is not restored into a different object, and a blob for another W is refused by [**dp\_nms\_set\_state()**](nms__core_8h.md#function-dp_nms_set_state). 


        

<hr>



### function dp\_nms\_update 

_Feed_ `n` _samples and emit the peaks they confirm._
```C++
size_t dp_nms_update (
    dp_nms_state_t * s,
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

The peaks are written to `out_idx` and `out_val`. The return value is their count, or `SIZE_MAX` if `max_out` is below `ceil`(n/(W+1)). A refusal consumes nothing and writes nothing; retry with a larger buffer and get the same output. 





        

<hr>



### function dp\_nms\_update\_max\_out 

_The most peaks an_ `update` _of_`n_in` _samples can emit._
```C++
size_t dp_nms_update_max_out (
    const dp_nms_state_t * s,
    size_t n_in
) 
```



Two peaks are at least W+1 apart, so `ceil`(n\_in/(W+1)) for this object's W. Size the output buffers with this: a buffer of this length can never be refused. 


        

<hr>
## Macro Definition Documentation





### define NMS\_STATE\_MAGIC 

```C++
#define NMS_STATE_MAGIC `DP_FOURCC ('N', 'M', 'S', '_')`
```



FourCC tag ("NMS\_") stamped in a state blob's header. 


        

<hr>



### define NMS\_STATE\_VERSION 

```C++
#define NMS_STATE_VERSION `1u`
```



Layout version of the NMS state blob; see [**dp\_nms\_state\_bytes()**](nms__core_8h.md#function-dp_nms_state_bytes). 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/nms/nms_core.h`

