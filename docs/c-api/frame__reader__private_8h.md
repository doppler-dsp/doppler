

# File frame\_reader\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**frame\_reader**](dir_fe4901fd11a25fc927b4a9303b8401c3.md) **>** [**frame\_reader\_private.h**](frame__reader__private_8h.md)

[Go to the source code of this file](frame__reader__private_8h_source.md)

_A frame reader inside a receiver: push a few bits at a time and gather the frames of a whole call._ [More...](#detailed-description)

* `#include "doppler/frame_reader/frame_reader_core.h"`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**dp\_\_frame\_told\_t**](structdp____frame__told__t.md) <br> |






















## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**dp\_\_frame\_reader\_drop\_rows**](#function-dp__frame_reader_drop_rows) ([**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* state) <br>_Drop the rows gathered so far, and the bits that go with them._  |
|  void | [**dp\_\_frame\_reader\_lost**](#function-dp__frame_reader_lost) ([**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* state) <br>_The signal is lost:_ [_**dp\_frame\_reader\_end()**_](frame__reader__core_8h.md#function-dp_frame_reader_end) _, with a frame under way counted as bad. It was sent and did not arrive._ |
|  size\_t | [**dp\_\_frame\_reader\_push\_on**](#function-dp__frame_reader_push_on) ([**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* state, const uint8\_t \* bits, size\_t n) <br>[_**dp\_frame\_reader\_push()**_](frame__reader__core_8h.md#function-dp_frame_reader_push) _, with the rows of earlier pushes kept: its own come after them._ |
|  int | [**dp\_\_frame\_reader\_told**](#function-dp__frame_reader_told) (const [**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* state, size\_t i, [**dp\_\_frame\_told\_t**](structdp____frame__told__t.md) \* out) <br>_A frame of the last push, a failed one too._  |
|  uint64\_t | [**dp\_\_frame\_reader\_told\_last**](#function-dp__frame_reader_told_last) (const [**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* state) <br>_How many frames_ [_**dp\_\_frame\_reader\_told()**_](frame__reader__private_8h.md#function-dp__frame_reader_told) _has numbered so far._ |
|  uint64\_t | [**dp\_\_frame\_reader\_told\_starts**](#function-dp__frame_reader_told_starts) (const [**dp\_frame\_reader\_state\_t**](structdp__frame__reader__state__t.md) \* state) <br>_How often that number has started again from 0._  |



























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_\_FRAME\_READER\_BAD**](frame__reader__private_8h.md#define-dp__frame_reader_bad)  `16u`<br> |

## Detailed Description


[**dp\_frame\_reader\_push()**](frame__reader__core_8h.md#function-dp_frame_reader_push) keeps the frames of one push. A receiver demodulates a code period at a time, so it pushes many times in one call of its own and wants the frames of all of them. For the library's receivers only: no caller is promised these. 


    
## Public Functions Documentation




### function dp\_\_frame\_reader\_drop\_rows 

_Drop the rows gathered so far, and the bits that go with them._ 
```C++
void dp__frame_reader_drop_rows (
    dp_frame_reader_state_t * state
) 
```





**Parameters:**


* `state` the reader. 




        

<hr>



### function dp\_\_frame\_reader\_lost 

_The signal is lost:_ [_**dp\_frame\_reader\_end()**_](frame__reader__core_8h.md#function-dp_frame_reader_end) _, with a frame under way counted as bad. It was sent and did not arrive._
```C++
void dp__frame_reader_lost (
    dp_frame_reader_state_t * state
) 
```



Its length has been read, or all frames have one length; and no fixed field that has come in is wrong.




**Parameters:**


* `state` the reader. 




        

<hr>



### function dp\_\_frame\_reader\_push\_on 

[_**dp\_frame\_reader\_push()**_](frame__reader__core_8h.md#function-dp_frame_reader_push) _, with the rows of earlier pushes kept: its own come after them._
```C++
size_t dp__frame_reader_push_on (
    dp_frame_reader_state_t * state,
    const uint8_t * bits,
    size_t n
) 
```





**Parameters:**


* `state` the reader. 
* `bits` hard bits, one per element. 
* `n` how many. 



**Returns:**

frames given out by this call. 





        

<hr>



### function dp\_\_frame\_reader\_told 

_A frame of the last push, a failed one too._ 
```C++
int dp__frame_reader_told (
    const dp_frame_reader_state_t * state,
    size_t i,
    dp__frame_told_t * out
) 
```



[**dp\_frame\_reader\_frames()**](frame__reader__core_8h.md#function-dp_frame_reader_frames) has those that passed or have no check. Here are also those that were counted as bad, each at the moment it is counted: when the longest frame from its start on would have ended. So it can come after a frame that started later; `at` has the order on the air.




**Parameters:**


* `state` the reader. 
* `i` which one, from 0. 
* `out` receives it; its bits are valid until the next push. 



**Returns:**

1, or 0 when the last push had no such frame. 





        

<hr>



### function dp\_\_frame\_reader\_told\_last 

_How many frames_ [_**dp\_\_frame\_reader\_told()**_](frame__reader__private_8h.md#function-dp__frame_reader_told) _has numbered so far._
```C++
uint64_t dp__frame_reader_told_last (
    const dp_frame_reader_state_t * state
) 
```





**Parameters:**


* `state` the reader. 



**Returns:**

the newest one's number, or 0. 





        

<hr>



### function dp\_\_frame\_reader\_told\_starts 

_How often that number has started again from 0._ 
```C++
uint64_t dp__frame_reader_told_starts (
    const dp_frame_reader_state_t * state
) 
```



It does with reset() and set\_state(). The number alone doesn't show it: by the next look it can be as large as before, or larger.




**Parameters:**


* `state` the reader. 



**Returns:**

0 from creation on, and one more each time. 





        

<hr>
## Macro Definition Documentation





### define DP\_\_FRAME\_READER\_BAD 

```C++
#define DP__FRAME_READER_BAD `16u`
```



How many failed frames of one push are kept with their bits: the newest. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/frame_reader/frame_reader_private.h`

