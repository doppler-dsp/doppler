

# File dll\_private.h



[**FileList**](files.md) **>** [**dll**](dir_c5ff741ba8e1e68126223ee4df379547.md) **>** [**dll\_private.h**](dll__private_8h.md)

[Go to the source code of this file](dll__private_8h_source.md)

[_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _, saying also where its partials closed._[More...](#detailed-description)

* `#include "doppler/dll/dll_core.h"`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  size\_t | [**dp\_\_dll\_steps\_at**](#function-dp__dll_steps_at) ([**dp\_dll\_state\_t**](structdp__dll__state__t.md) \* state, const float \_Complex \* x, size\_t x\_len, float \_Complex \* out, int64\_t \* at, size\_t max\_out) <br>[_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _, and the input sample each output closed on._ |




























## Detailed Description


For an object that runs a Dll inside itself and has to say on which of its own input samples something was observed. Not public API: nothing here is exported or promised. 


    
## Public Functions Documentation




### function dp\_\_dll\_steps\_at 

[_**dp\_dll\_steps()**_](dll__core_8h.md#function-dp_dll_steps) _, and the input sample each output closed on._
```C++
size_t dp__dll_steps_at (
    dp_dll_state_t * state,
    const float _Complex * x,
    size_t x_len,
    float _Complex * out,
    int64_t * at,
    size_t max_out
) 
```



The same kernel and the same outputs. An epoch's partials come out together, when it closes, so all but the last closed before the sample they came out on, and maybe in an earlier call.




**Parameters:**


* `state` Must be non-NULL. 
* `x` Input samples. 
* `x_len` Their count. 
* `out` Outputs, as [**dp\_dll\_steps()**](dll__core_8h.md#function-dp_dll_steps). 
* `at` For each output the sample of `x` it closed on, below 0 for one of an earlier call: -1 is the last sample of the call before. Never falling. NULL for none. 
* `max_out` Capacity of `out` and `at`. 



**Returns:**

Outputs written. 





        

<hr>

------------------------------
The documentation for this class was generated from the following file `native/inc/doppler/dll/dll_private.h`

