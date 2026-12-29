

# File frame\_truth.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame\_reader**](dir_fe4901fd11a25fc927b4a9303b8401c3.md) **>** [**frame\_truth.h**](frame__truth_8h.md)

[Go to the source code of this file](frame__truth_8h_source.md)

_Received frames compared with what was sent._ [More...](#detailed-description)

* `#include <stddef.h>`
* `#include <stdint.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_frame\_truth\_counts\_t**](structdp__frame__truth__counts__t.md) <br>_How the frames came out, and what could not be told._  |
| struct | [**dp\_frame\_truth\_geometry\_t**](structdp__frame__truth__geometry__t.md) <br>_What the part asks of its owner._  |
| struct | [**dp\_frame\_truth\_row\_t**](structdp__frame__truth__row__t.md) <br>_One sent frame, decided._  |
| struct | [**dp\_frame\_truth\_start\_t**](structdp__frame__truth__start__t.md) <br>_A marker that was found, and what its owner made of it._  |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef struct dp\_frame\_truth | [**dp\_frame\_truth\_t**](#typedef-dp_frame_truth_t)  <br>_Internal._  |




















## Public Functions

| Type | Name |
| ---: | :--- |
|  const char \* | [**dp\_frame\_truth\_add**](#function-dp_frame_truth_add) ([**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t, const uint8\_t \* data, size\_t n) <br>_The data of the next frame sent._  |
|  void | [**dp\_frame\_truth\_bits**](#function-dp_frame_truth_bits) (const [**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t, uint64\_t \* wrong, uint64\_t \* bits) <br>_The data bits compared._  |
|  void | [**dp\_frame\_truth\_break**](#function-dp_frame_truth_break) ([**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t) <br>_The stream breaks here: what comes next does not follow on._  |
|  void | [**dp\_frame\_truth\_clear\_rows**](#function-dp_frame_truth_clear_rows) ([**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t) <br>_Forget the rows given out so far; the counts stay._  |
|  [**dp\_frame\_truth\_counts\_t**](structdp__frame__truth__counts__t.md) | [**dp\_frame\_truth\_counts**](#function-dp_frame_truth_counts) (const [**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t) <br>_The counts._  |
|  [**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* | [**dp\_frame\_truth\_create**](#function-dp_frame_truth_create) (const [**dp\_frame\_truth\_geometry\_t**](structdp__frame__truth__geometry__t.md) \* g) <br>_Create with nothing to compare with._  |
|  void | [**dp\_frame\_truth\_destroy**](#function-dp_frame_truth_destroy) ([**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t) <br>_Release it._  |
|  const [**dp\_frame\_truth\_row\_t**](structdp__frame__truth__row__t.md) \* | [**dp\_frame\_truth\_rows**](#function-dp_frame_truth_rows) (const [**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t, size\_t \* n) <br>_The rows since_ [_**dp\_frame\_truth\_clear\_rows()**_](frame__truth_8h.md#function-dp_frame_truth_clear_rows) _._ |
|  const char \* | [**dp\_frame\_truth\_set\_pn**](#function-dp_frame_truth_set_pn) ([**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t, uint32\_t length, uint64\_t poly) <br>_The data of all frames is a PN sequence._  |
|  void | [**dp\_frame\_truth\_start**](#function-dp_frame_truth_start) ([**dp\_frame\_truth\_t**](frame__truth_8h.md#typedef-dp_frame_truth_t) \* t, const [**dp\_frame\_truth\_start\_t**](structdp__frame__truth__start__t.md) \* s, const uint64\_t \* later, size\_t n) <br>_A start whose bits are all in. Starts come in stream order._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_FRAME\_TRUTH\_PFA**](frame__truth_8h.md#define-dp_frame_truth_pfa)  `1e-6`<br>_How often random data may pass for a frame that was sent, over all the places it is compared with._  |

## Detailed Description


A part of the frame reader ([**frame\_reader\_core.h**](frame__reader__core_8h.md)), which owns the calls a user makes. This part is told what was sent, a list of frames or a PN sequence, and of each start that was found. It says which sent frame a start is, or that this cannot be told, and counts.


It knows nothing of markers, codes or streams. Its owner gives it three functions ([**dp\_frame\_truth\_geometry\_t**](structdp__frame__truth__geometry__t.md)) for that.


Why it places frames as it does: docs/design/frame-truth.md. 


    
## Public Types Documentation




### typedef dp\_frame\_truth\_t 

_Internal._ 
```C++
typedef struct dp_frame_truth dp_frame_truth_t;
```




<hr>
## Public Functions Documentation




### function dp\_frame\_truth\_add 

_The data of the next frame sent._ 
```C++
const char * dp_frame_truth_add (
    dp_frame_truth_t * t,
    const uint8_t * data,
    size_t n
) 
```





**Parameters:**


* `t` the part. 
* `data` its bits, one per element; copied. 
* `n` how many. 



**Returns:**

NULL, or a static sentence that says why it is refused. 





        

<hr>



### function dp\_frame\_truth\_bits 

_The data bits compared._ 
```C++
void dp_frame_truth_bits (
    const dp_frame_truth_t * t,
    uint64_t * wrong,
    uint64_t * bits
) 
```





**Parameters:**


* `t` the part. 
* `wrong` how many were wrong. 
* `bits` how many there were. 




        

<hr>



### function dp\_frame\_truth\_break 

_The stream breaks here: what comes next does not follow on._ 
```C++
void dp_frame_truth_break (
    dp_frame_truth_t * t
) 
```





**Parameters:**


* `t` the part. 




        

<hr>



### function dp\_frame\_truth\_clear\_rows 

_Forget the rows given out so far; the counts stay._ 
```C++
void dp_frame_truth_clear_rows (
    dp_frame_truth_t * t
) 
```





**Parameters:**


* `t` the part. 




        

<hr>



### function dp\_frame\_truth\_counts 

_The counts._ 
```C++
dp_frame_truth_counts_t dp_frame_truth_counts (
    const dp_frame_truth_t * t
) 
```





**Parameters:**


* `t` the part. 



**Returns:**

how the sent frames came out. 





        

<hr>



### function dp\_frame\_truth\_create 

_Create with nothing to compare with._ 
```C++
dp_frame_truth_t * dp_frame_truth_create (
    const dp_frame_truth_geometry_t * g
) 
```





**Parameters:**


* `g` what the owner answers; copied, and its `ctx` is not looked into. 



**Returns:**

the part; free it with [**dp\_frame\_truth\_destroy()**](frame__truth_8h.md#function-dp_frame_truth_destroy). 





        

<hr>



### function dp\_frame\_truth\_destroy 

_Release it._ 
```C++
void dp_frame_truth_destroy (
    dp_frame_truth_t * t
) 
```





**Parameters:**


* `t` the part; may be NULL. 




        

<hr>



### function dp\_frame\_truth\_rows 

_The rows since_ [_**dp\_frame\_truth\_clear\_rows()**_](frame__truth_8h.md#function-dp_frame_truth_clear_rows) _._
```C++
const dp_frame_truth_row_t * dp_frame_truth_rows (
    const dp_frame_truth_t * t,
    size_t * n
) 
```





**Parameters:**


* `t` the part. 
* `n` how many. 



**Returns:**

the first; valid until the next start or clearing. 





        

<hr>



### function dp\_frame\_truth\_set\_pn 

_The data of all frames is a PN sequence._ 
```C++
const char * dp_frame_truth_set_pn (
    dp_frame_truth_t * t,
    uint32_t length,
    uint64_t poly
) 
```





**Parameters:**


* `t` the part. 
* `length` of its register, 2 to 62 bits. 
* `poly` the polynomial, as [**dp\_pn\_create()**](pn__core_8h.md#function-dp_pn_create) takes it; 0: the library's for that length. 



**Returns:**

NULL, or a static sentence that says why it is refused. 





        

<hr>



### function dp\_frame\_truth\_start 

_A start whose bits are all in. Starts come in stream order._ 
```C++
void dp_frame_truth_start (
    dp_frame_truth_t * t,
    const dp_frame_truth_start_t * s,
    const uint64_t * later,
    size_t n
) 
```





**Parameters:**


* `t` the part. 
* `s` the start. 
* `later` the places of the markers after it that may be frames. 
* `n` how many. 




        

<hr>
## Macro Definition Documentation





### define DP\_FRAME\_TRUTH\_PFA 

_How often random data may pass for a frame that was sent, over all the places it is compared with._ 
```C++
#define DP_FRAME_TRUTH_PFA `1e-6`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_truth.h`

