

# File dp\_live\_async\_dsss.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_live**](dir_a97bb27cfdedd14a0f8ccc2ee38f68fd.md) **>** [**dp\_live\_async\_dsss.h**](dp__live__async__dsss_8h.md)

[Go to the documentation of this file](dp__live__async__dsss_8h.md)


```C++

#ifndef DP_LIVE_ASYNC_DSSS_H
#define DP_LIVE_ASYNC_DSSS_H

#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/dp_live/dp_live_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  void dp_async_dsss_receiver_live (const dp_async_dsss_receiver_state_t *rx,
                                    dp_live_t                            *at);

  void dp_async_dsss_pool_live (const dp_async_dsss_pool_state_t *pool,
                                dp_live_t                        *live);

#ifdef __cplusplus
}
#endif

#endif /* DP_LIVE_ASYNC_DSSS_H */
```


