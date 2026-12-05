

# File ddc\_private.h



[**FileList**](files.md) **>** [**ddc**](dir_4a67ebc391a3fd8e8259ec0993c7169b.md) **>** [**ddc\_private.h**](ddc__private_8h.md)

[Go to the source code of this file](ddc__private_8h_source.md)

_A DDC's push with each output's place on the cascade's input._ [More...](#detailed-description)

* `#include "doppler/ddc/ddc_core.h"`
* `#include <stddef.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_\_ddc\_execute\_ctrl\_push\_pos**](#function-dp__ddc_execute_ctrl_push_pos) ([**dp\_ddc\_state\_t**](ddc__core_8h.md#typedef-dp_ddc_state_t) \* s, float \_Complex x, double rate\_ctrl, double freq\_ctrl, float \_Complex \* out, double \* pos, size\_t max\_out) <br>[_**dp\_ddc\_execute\_ctrl\_push\_tap2()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2) _with no taps, also returning each output's place._ |




























## Detailed Description


Kept out of [**ddc\_core.h**](ddc__core_8h.md) because its one caller is MpskReceiver's strobe time (doppler#3177), in C. A `_private.h` is not exported from the shared library (check\_installed\_headers.py), and a public header must not include it. 


    
## Public Functions Documentation




### function dp\_\_ddc\_execute\_ctrl\_push\_pos 

[_**dp\_ddc\_execute\_ctrl\_push\_tap2()**_](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2) _with no taps, also returning each output's place._
```C++
size_t dp__ddc_execute_ctrl_push_pos (
    dp_ddc_state_t * s,
    float _Complex x,
    double rate_ctrl,
    double freq_ctrl,
    float _Complex * out,
    double * pos,
    size_t max_out
) 
```



The mix and the cascade's call are the tap form's, so `out` is bit for bit its output from the same state and input. `pos[j]` is [**dp\_\_RateConverter\_execute\_ctrl\_push\_pos()**](RateConverter__private_8h.md#function-dp__rateconverter_execute_ctrl_push_pos)'s: the tick's place in terminal-stage inputs, relative to the one this sample offers it. The mix adds no delay, so dp\_\_RateConverter\_pos\_to\_input() on the DDC's converter puts it on this DDC's input clock.




**Parameters:**


* `s` Must be non-NULL. 
* `x` One input sample. 
* `rate_ctrl` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2). 
* `freq_ctrl` As [**dp\_ddc\_execute\_ctrl\_push\_tap2()**](ddc__core_8h.md#function-dp_ddc_execute_ctrl_push_tap2). 
* `out` Terminal outputs. 
* `pos` Their places, parallel to `out`. Must be non-NULL. 
* `max_out` Capacity of `out` and `pos`. 



**Returns:**

Number of terminal outputs written. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/ddc/ddc_private.h`

