

# File console\_core.h

[**File List**](files.md) **>** [**console**](dir_dc604832490d5e3e2ba516695480fc51.md) **>** [**console\_core.h**](console__core_8h.md)

[Go to the documentation of this file](console__core_8h.md)


```C++

#ifndef DP_CONSOLE_CORE_H
#define DP_CONSOLE_CORE_H

#include "doppler/dp_live/dp_live_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct dp_console dp_console_t;

  dp_console_t *dp_console_start (const dp_live_t *live, const char *screen,
                                  const char **why);

  void dp_console_wait (const dp_console_t *con);

  int dp_console_stop (dp_console_t *con);

#ifdef __cplusplus
}
#endif

#endif /* DP_CONSOLE_CORE_H */
```


