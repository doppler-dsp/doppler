

# File resamp\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**resamp**](dir_9d8524a806701f72e323943267d27190.md) **>** [**resamp\_private.h**](resamp__private_8h.md)

[Go to the source code of this file](resamp__private_8h_source.md)

_Whether a resampler's control port owes an output._ [More...](#detailed-description)

* `#include "doppler/resamp/resamp_core.h"`
* `#include <stdint.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_\_resamp\_pushes\_until**](#function-dp__resamp_pushes_until) (const [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md) \* s, size\_t k, double ctrl) <br>_The pushes until the_ `k-th` _output from here, that one's included._ |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  int | [**dp\_\_resamp\_owes**](#function-dp__resamp_owes) (const [**dp\_resamp\_state\_t**](structdp__resamp__state__t.md) \* s) <br>_Whether an output that had no room is still to come._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_\_RESAMP\_PUSHED**](resamp__private_8h.md#define-dp__resamp_pushed)  `SIZE\_MAX`<br> |

## Detailed Description


Kept out of [**resamp\_core.h**](resamp__core_8h.md) because its users are the resampler and the converter built on it, in C. A `_private.h` is not exported from the shared library (check\_installed\_headers.py), and a public header must not include it. 


    
## Public Functions Documentation




### function dp\_\_resamp\_pushes\_until 

_The pushes until the_ `k-th` _output from here, that one's included._
```C++
size_t dp__resamp_pushes_until (
    const dp_resamp_state_t * s,
    size_t k,
    double ctrl
) 
```



With `ctrl` on every one of them, the k-th output comes from that push and from none before. Where a push has no room for all its outputs, they come later than this says, never sooner.




**Parameters:**


* `s` Must be non-NULL. 
* `k` Which output, 1 for the next. 
* `ctrl` As [**dp\_resamp\_execute\_ctrl\_push()**](resamp__core_8h.md#function-dp_resamp_execute_ctrl_push). 



**Returns:**

The count, 1 or more. 





        

<hr>
## Public Static Functions Documentation




### function dp\_\_resamp\_owes 

_Whether an output that had no room is still to come._ 
```C++
static inline int dp__resamp_owes (
    const dp_resamp_state_t * s
) 
```



The push form always takes its sample. One whose outputs do not all fit is loaded ahead of them, and they then come from a filter that has moved on: late, and wrong. One is owed while more samples are loaded ahead than the next output still waits for.




**Parameters:**


* `s` Must be non-NULL. 



**Returns:**

1 if an output is owed, else 0. 





        

<hr>
## Macro Definition Documentation





### define DP\_\_RESAMP\_PUSHED 

```C++
#define DP__RESAMP_PUSHED `SIZE_MAX`
```



The `consumed` of a resampler whose last call was a push. No block has this length. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/resamp/resamp_private.h`

