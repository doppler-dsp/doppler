

# File dp\_live\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_live**](dir_a97bb27cfdedd14a0f8ccc2ee38f68fd.md) **>** [**dp\_live\_core.h**](dp__live__core_8h.md)

[Go to the documentation of this file](dp__live__core_8h.md)


```C++

#ifndef DP_LIVE_CORE_H
#define DP_LIVE_CORE_H

#include "doppler/clib_common.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_LIVE_FORM 1

#define DP_LIVE_MAX_BYTES ((1u << 20) - 64u)

#define DP_LIVE_PERIOD_S 0.2

  typedef struct dp_live dp_live_t;

  dp_live_t *dp_live_create (const char *where);

  void dp_live_destroy (dp_live_t *live);

  dp_live_t *dp_live_item (dp_live_t *live, const char *prefix, size_t i);

  int dp_live_set (dp_live_t *at, const char *name, double value);

  int dp_live_set_text (dp_live_t *at, const char *name, const char *text);

  int dp_live_set_speed (dp_live_t *at, double ns, double fs);

  int dp_live_lost (dp_live_t *live, uint64_t n);

  int dp_live_behind (dp_live_t *live, double seconds);

  void dp_live_make_due (dp_live_t *live);

  int dp_live_send (dp_live_t *live);

  dp_live_t *dp_live_open (const char *where, const char **why);

  size_t dp_live_read (const dp_live_t *live, void *out, size_t max_out);

  size_t dp_live_read_json (const dp_live_t *live, char *out, size_t max_out);

  const char *dp_live_problem (const dp_live_t *live);

  const char *dp_live_path (const dp_live_t *live);

#ifdef __cplusplus
}
#endif

#endif /* DP_LIVE_CORE_H */
```


