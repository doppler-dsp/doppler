

# File bpsk\_only\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dsss\_receiver**](dir_6f60e61f873068f58aa42ec05bfb1a20.md) **>** [**bpsk\_only\_private.h**](bpsk__only__private_8h.md)

[Go to the documentation of this file](bpsk__only__private_8h.md)


```C++

#ifndef DP_BPSK_ONLY_PRIVATE_H
#define DP_BPSK_ONLY_PRIVATE_H

#include <stdio.h>

static inline const char *
dp_bpsk_only_why (int m)
{
#ifdef __cplusplus
  static thread_local char buf[224];
#else
  static _Thread_local char buf[224];
#endif
  if (m == 2)
    return NULL;
  (void)snprintf (buf, sizeof buf,
                  "m = %d is not supported yet: this receiver takes BPSK only "
                  "(m = 2). For QPSK or 8PSK, despread the signal first and "
                  "give the result to MpskReceiver, which decodes both.",
                  m);
  return buf;
}

#endif /* DP_BPSK_ONLY_PRIVATE_H */
```


