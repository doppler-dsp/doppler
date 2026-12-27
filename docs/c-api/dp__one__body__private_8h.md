

# File dp\_one\_body\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_one\_body\_private.h**](dp__one__body__private_8h.md)

[Go to the source code of this file](dp__one__body__private_8h_source.md)

_One compiled body for a function, whoever calls it._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  float \_Complex | [**dp\_in\_order\_cf32**](#function-dp_in_order_cf32) (float \_Complex v) <br>_A value as computed, which nothing after it is reordered with._  |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_ONE\_BODY**](dp__one__body__private_8h.md#define-dp_one_body)  `\_\_attribute\_\_ ((noinline))`<br>_Put before a function's definition: never inlined, never cloned._  |

## Detailed Description


The library builds with `-ffast-math`, so a function that is inlined into two callers, or cloned for one of them, becomes two pieces of machine code whose results can differ in the last bit: each is fused and reordered on its own. Where two callers have to agree to the bit, the function is defined with this:



* a loop that runs the same with telemetry attached and without (docs/design/telemetry.md);
* a gain a constructor and a restore both compute (doppler#2103);
* a correlator's row, alone or in a batch (doppler#2831).




One function can still hold two loops. An argument that is constant through a loop and chooses something in it lets the compiler build the loop once for each value ("unswitching"): GCC 15 did on AArch64 with a loop told whether to stop at an event, and the two rounded differently. Such an argument is `volatile`, so that it is read where it is used. `make lint-one-body` holds both. 


    
## Public Static Functions Documentation




### function dp\_in\_order\_cf32 

_A value as computed, which nothing after it is reordered with._ 
```C++
static inline float _Complex dp_in_order_cf32 (
    float _Complex v
) 
```



For a running sum that is carried from one block to the next: `sum = dp_in_order_cf32 (sum + x)`. `-ffast-math` lets the compiler add a block's samples together first and the carried sum last, and then the rounding depends on where the blocks begin. The value passes through here in its registers, unseen by the compiler and at no instruction's cost, so each addition is done where it stands.




**Parameters:**


* `v` The value. 



**Returns:**

`v`, to the bit. 





        

<hr>
## Macro Definition Documentation





### define DP\_ONE\_BODY 

_Put before a function's definition: never inlined, never cloned._ 
```C++
#define DP_ONE_BODY `__attribute__ ((noinline))`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_one_body_private.h`

