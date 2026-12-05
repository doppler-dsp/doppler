

# File mpsk\_receiver\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**mpsk\_receiver**](dir_7dd9db0064eee02f2344cc7ae60c611e.md) **>** [**mpsk\_receiver\_private.h**](mpsk__receiver__private_8h.md)

[Go to the documentation of this file](mpsk__receiver__private_8h.md)


```C++

#ifndef MPSK_RECEIVER_PRIVATE_H
#define MPSK_RECEIVER_PRIVATE_H

#include "doppler/mpsk_receiver/mpsk_receiver_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

size_t dp__mpsk_receiver_steps_at (dp_mpsk_receiver_state_t *state,
                                   const float _Complex *x, size_t x_len,
                                   float _Complex *out, double *at,
                                   size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* MPSK_RECEIVER_PRIVATE_H */
```


