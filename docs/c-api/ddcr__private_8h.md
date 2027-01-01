

# File ddcr\_private.h



[**FileList**](files.md) **>** [**ddcr**](dir_18bb1adfae8df578c1da0090bbf10ccf.md) **>** [**ddcr\_private.h**](ddcr__private_8h.md)

[Go to the source code of this file](ddcr__private_8h_source.md)

_A Ddcr's pushes by blocks, at controls that stand still._ [More...](#detailed-description)

* `#include "doppler/ddcr/ddcr_core.h"`
* `#include <stddef.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_\_ddcr\_push\_until**](#function-dp__ddcr_push_until) ([**dp\_ddcr\_state\_t**](ddcr__core_8h.md#typedef-dp_ddcr_state_t) \* s, const float \* x, size\_t \* n, size\_t k, double rate\_ctrl, double freq\_ctrl, float \_Complex \* mix, float \_Complex \* out, size\_t max\_out) <br>[_**dp\_ddcr\_execute\_ctrl\_push()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push) _on one sample after another, at one pair of controls, and no further than the_`k-th` _output: the same outputs and the same state._[_**dp\_\_ddc\_push\_until()**_](ddc__private_8h.md#function-dp__ddc_push_until) _for a real input._ |




























## Detailed Description


Kept out of [**ddcr\_core.h**](ddcr__core_8h.md) because the one caller is MpskReceiver, in C, as [**ddc\_private.h**](ddc__private_8h.md) is. A `_private.h` is not exported from the shared library (check\_installed\_headers.py), and a public header must not include it. 


    
## Public Functions Documentation




### function dp\_\_ddcr\_push\_until 

[_**dp\_ddcr\_execute\_ctrl\_push()**_](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push) _on one sample after another, at one pair of controls, and no further than the_`k-th` _output: the same outputs and the same state._[_**dp\_\_ddc\_push\_until()**_](ddc__private_8h.md#function-dp__ddc_push_until) _for a real input._
```C++
size_t dp__ddcr_push_until (
    dp_ddcr_state_t * s,
    const float * x,
    size_t * n,
    size_t k,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * mix,
    float _Complex * out,
    size_t max_out
) 
```





**Parameters:**


* `s` Must be non-NULL, its converter's last stage a resampler. 
* `x` The samples. 
* `n` As [**dp\_\_ddc\_push\_until()**](ddc__private_8h.md#function-dp__ddc_push_until). 
* `k` As [**dp\_\_ddc\_push\_until()**](ddc__private_8h.md#function-dp__ddc_push_until). 
* `rate_ctrl` As [**dp\_ddcr\_execute\_ctrl\_push()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push). 
* `freq_ctrl` As [**dp\_ddcr\_execute\_ctrl\_push()**](ddcr__core_8h.md#function-dp_ddcr_execute_ctrl_push). 
* `mix` Scratch for n / 2 + 1 samples. 
* `out` Terminal outputs. 
* `max_out` Capacity of `out`. Must be room for all of them. 



**Returns:**

Number of terminal outputs written. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ddcr/ddcr_private.h`

