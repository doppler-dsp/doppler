

# File dp\_one\_body\_private.h



[**FileList**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_one\_body\_private.h**](dp__one__body__private_8h.md)

[Go to the source code of this file](dp__one__body__private_8h_source.md)

_One compiled body for a function, whoever calls it._ [More...](#detailed-description)

* `#include "doppler/clib_common.h"`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef float \_Complex | [**dp\_sum\_cf32\_t**](#typedef-dp_sum_cf32_t)  <br>_A running sum of complex samples, added one by one in order._  |






















## Public Static Functions

| Type | Name |
| ---: | :--- |
|  [**dp\_sum\_cf32\_t**](dp__one__body__private_8h.md#typedef-dp_sum_cf32_t) | [**dp\_sum\_cf32**](#function-dp_sum_cf32) (float \_Complex v) <br> |
|  [**dp\_sum\_cf32\_t**](dp__one__body__private_8h.md#typedef-dp_sum_cf32_t) | [**dp\_sum\_cf32\_add**](#function-dp_sum_cf32_add) ([**dp\_sum\_cf32\_t**](dp__one__body__private_8h.md#typedef-dp_sum_cf32_t) s, float \_Complex x) <br> |
|  float \_Complex | [**dp\_sum\_cf32\_value**](#function-dp_sum_cf32_value) ([**dp\_sum\_cf32\_t**](dp__one__body__private_8h.md#typedef-dp_sum_cf32_t) s) <br> |

























## Macros

| Type | Name |
| ---: | :--- |
| define  | [**DP\_ONE\_BODY**](dp__one__body__private_8h.md#define-dp_one_body)  `\_\_attribute\_\_ ((noinline))`<br>_Put before a function's definition: never inlined, never cloned._  |
| define  | [**DP\_SCALAR\_LOOP**](dp__one__body__private_8h.md#define-dp_scalar_loop)  <br>_Put before a_ `for` _: every sample goes through the same scalar code._ |

## Detailed Description


The library builds with `-ffast-math`, so a function that is inlined into two callers, or cloned for one of them, becomes two pieces of machine code whose results can differ in the last bit: each is fused and reordered on its own. Where two callers have to agree to the bit, the function is defined with this:



* a loop that runs the same with telemetry attached and without (docs/design/telemetry.md);
* a gain a constructor and a restore both compute (doppler#2103);
* a correlator's row, alone or in a batch (doppler#2831).




One function can still hold two loops. An argument that is constant through a loop and chooses something in it lets the compiler build the loop once for each value ("unswitching"): GCC 15 did on AArch64 with a loop told whether to stop at an event, and the two rounded differently. Such an argument is `volatile`, so that it is read where it is used. `make lint-one-body` holds both. 


    
## Public Types Documentation




### typedef dp\_sum\_cf32\_t 

_A running sum of complex samples, added one by one in order._ 
```C++
typedef float _Complex dp_sum_cf32_t;
```



For a sum that is carried from one block to the next. `-ffast-math` lets the compiler add a block's own samples first and the carried sum last, and then the rounding depends on where the blocks begin. After each addition the sum passes through dp\_sum\_cf32\_add() in its register, unseen by the compiler and at no instruction's cost, so each addition is done where it stands.  How the sum is held is chosen here, by what the build may use, and no caller knows of it. One register for both parts makes one addition a sample where two registers make two. That is the faster form on AArch64 and with AVX or FMA; without them, on x86-64, two registers are faster. Read on the `steps` row of bench\_costas\_core (16 samples a symbol, #4202).


The two forms, and two builds, need not agree to the bit. A sum that steers an oscillator moves its phase by a rounding, and a sample whose phase lies at the edge of a table entry then reads the neighboring one: at most one entry, 2 pi / 65536 of that sample's level. 


        

<hr>
## Public Static Functions Documentation




### function dp\_sum\_cf32 

```C++
static inline dp_sum_cf32_t dp_sum_cf32 (
    float _Complex v
) 
```




<hr>



### function dp\_sum\_cf32\_add 

```C++
static inline dp_sum_cf32_t dp_sum_cf32_add (
    dp_sum_cf32_t s,
    float _Complex x
) 
```




<hr>



### function dp\_sum\_cf32\_value 

```C++
static inline float _Complex dp_sum_cf32_value (
    dp_sum_cf32_t s
) 
```




<hr>
## Macro Definition Documentation





### define DP\_ONE\_BODY 

_Put before a function's definition: never inlined, never cloned._ 
```C++
#define DP_ONE_BODY `__attribute__ ((noinline))`
```




<hr>



### define DP\_SCALAR\_LOOP 

_Put before a_ `for` _: every sample goes through the same scalar code._
```C++
#define DP_SCALAR_LOOP 
```



A vectorized loop has two bodies, the vector one and the one for the samples left over, and they can round a product differently. Which samples are left over depends on how the caller cut the stream, so the output would too, in its last bit. Clang vectorizes a complex product, also where cexpf() is expanded in place ([**dp\_complex.h**](dp__complex_8h.md), on Windows); on ARM64 its two bodies differ (doppler#4271). It costs a compiler that would not have vectorized the loop nothing, where DP\_ONE\_BODY costs a call a sample. 


        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dp_one_body_private.h`

