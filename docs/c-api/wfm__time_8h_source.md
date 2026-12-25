

# File wfm\_time.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_time.h**](wfm__time_8h.md)

[Go to the documentation of this file](wfm__time_8h.md)


```C++

#ifndef DP_WFM_TIME_H
#define DP_WFM_TIME_H

#include <stdint.h>

#define DP_WFM_J1950_UNIX_OFFSET_SEC 631152000.0

#define DP_WFM_TIMECODE_UNSET 0.0

static inline int
dp_wfm_timecode_is_set (double timecode)
{
  return timecode != DP_WFM_TIMECODE_UNSET;
}

static inline double
dp_wfm_j1950_to_unix_sec (double t_j1950)
{
  return t_j1950 - DP_WFM_J1950_UNIX_OFFSET_SEC;
}

static inline double
dp_wfm_unix_to_j1950_sec (double t_unix)
{
  return t_unix + DP_WFM_J1950_UNIX_OFFSET_SEC;
}

static inline int
dp_wfm_j1950_to_unix_ns (double t_j1950, uint64_t *out_ns)
{
  if (!out_ns || !dp_wfm_timecode_is_set (t_j1950))
    return -1;
  double secs = dp_wfm_j1950_to_unix_sec (t_j1950);
  if (secs < 0.0)
    return -1;
  *out_ns = (uint64_t) (secs * 1e9);
  return 0;
}

#endif /* DP_WFM_TIME_H */
```


