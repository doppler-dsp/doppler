

# File dll\_private.h

[**File List**](files.md) **>** [**dll**](dir_c5ff741ba8e1e68126223ee4df379547.md) **>** [**dll\_private.h**](dll__private_8h.md)

[Go to the documentation of this file](dll__private_8h.md)


```C++

#ifndef DP_DLL_PRIVATE_H
#define DP_DLL_PRIVATE_H

#include "doppler/dll/dll_core.h"

size_t dp__dll_steps_at (dp_dll_state_t *state, const float _Complex *x,
                         size_t x_len, float _Complex *out, int64_t *at,
                         size_t max_out);

#endif /* DP_DLL_PRIVATE_H */
```


