

# File wfm\_path.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_path.h**](wfm__path_8h.md)

[Go to the documentation of this file](wfm__path_8h.md)


```C++

#ifndef DP_WFM_PATH_H
#define DP_WFM_PATH_H

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define DP_WFM_PATH_WINDOWS 1
#else
#define DP_WFM_PATH_WINDOWS 0
#endif

static inline size_t
dp_wfm_dir_len (const char *path, int windows)
{
  const char *slash = strrchr (path, '/');
  const char *back  = windows ? strrchr (path, '\\') : NULL;
  if (back && (!slash || back > slash))
    slash = back;
  if (!slash)
    return 0;
  const size_t n = (size_t)(slash - path);
  return n + (size_t)(n == 0 || (windows && n == 2 && path[1] == ':'));
}

static inline int
dp_wfm_path_is_rooted (const char *path, int windows)
{
  return path[0] == '/'
         || (windows && (path[0] == '\\' || (path[0] && path[1] == ':')));
}

static inline void
dp_wfm_swap_ext (const char *path, const char *ext, char *out, size_t cap)
{
  const char *dot  = strrchr (path, '.');
  const char *name = path + dp_wfm_dir_len (path, DP_WFM_PATH_WINDOWS);
  size_t      base = (dot && dot >= name) ? (size_t)(dot - path)
                                          : strlen (path);
  snprintf (out, cap, "%.*s%s", (int)base, path, ext);
}

static inline void
dp_wfm_meta_path (const char *path, char *out, size_t cap)
{
  size_t n = strlen (path);
  if (n >= 11 && strcmp (path + n - 11, ".sigmf-data") == 0)
    dp_wfm_swap_ext (path, ".sigmf-meta", out, cap);
  else
    snprintf (out, cap, "%s.sigmf-meta", path);
}

#endif /* DP_WFM_PATH_H */
```


