

# File hbdecim\_private.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**hbdecim**](dir_29792a392a590bbead7fbef545faea73.md) **>** [**hbdecim\_private.h**](hbdecim__private_8h.md)

[Go to the documentation of this file](hbdecim__private_8h.md)


```C++

#ifndef DP_HBDECIM_PRIVATE_H
#define DP_HBDECIM_PRIVATE_H

#include "doppler/hbdecim/hbdecim_r2c_core.h"

#include <stddef.h>
#include <string.h>

int dp__hbdecim_r2c_holds (const dp_hbdecim_r2c_state_t *r);

#define DP_HB_BLOCK 128u
#define DP_HB_TAPS_MAX 128u
#if defined(__x86_64__) || defined(_M_X64)
#define DP_HB_RUN_MIN 16u
#else
#define DP_HB_RUN_MIN 128u
#endif

#define DP_HB_DELAY_LINES(pfx, STATE_T, IN_T, OUT_RUN)                        \
  static inline void pfx##_push (STATE_T *r, IN_T even, IN_T odd)             \
  {                                                                           \
    r->even_head = (r->even_head - 1) & r->even_mask;                         \
    r->odd_head  = (r->odd_head - 1) & r->even_mask;                          \
    r->even_buf[r->even_head]               = even;                           \
    r->even_buf[r->even_head + r->even_cap] = even;                           \
    r->odd_buf[r->odd_head]                 = odd;                            \
    r->odd_buf[r->odd_head + r->even_cap]   = odd;                            \
  }                                                                           \
                                                                              \
  static inline void pfx##_pair (STATE_T *r, IN_T even, IN_T odd,             \
                                 float _Complex *out)                         \
  {                                                                           \
    pfx##_push (r, even, odd);                                                \
    OUT_RUN (r, &r->even_buf[r->even_head], &r->odd_buf[r->odd_head], 1,      \
             out);                                                            \
  }                                                                           \
                                                                              \
  static void pfx##_blocks (STATE_T *r, const IN_T *in, size_t n,             \
                            float _Complex *out)                              \
  {                                                                           \
    const size_t N = r->num_taps;                                             \
    IN_T         e[DP_HB_BLOCK + DP_HB_TAPS_MAX];                             \
    IN_T         o[DP_HB_BLOCK + DP_HB_TAPS_MAX];                             \
                                                                              \
    memcpy (e, &r->even_buf[r->even_head], N * sizeof *e);                    \
    memcpy (o, &r->odd_buf[r->odd_head], N * sizeof *o);                      \
    /* Only the last even_cap pairs stay in the rings. */                     \
    const size_t keep = n < r->even_cap ? n : r->even_cap;                    \
    r->even_head      = (r->even_head - (n - keep)) & r->even_mask;           \
    r->odd_head       = (r->odd_head - (n - keep)) & r->even_mask;            \
    for (size_t m = n - keep; m < n; m++)                                     \
      pfx##_push (r, in[2 * m], in[2 * m + 1]);                               \
    for (size_t m = 0; m < n;)                                                \
      {                                                                       \
        const size_t c = n - m < DP_HB_BLOCK ? n - m : DP_HB_BLOCK;           \
        memmove (e + c, e, N * sizeof *e);                                    \
        memmove (o + c, o, N * sizeof *o);                                    \
        for (size_t i = 0; i < c; i++)                                        \
          {                                                                   \
            e[c - 1 - i] = in[2 * (m + i)];                                   \
            o[c - 1 - i] = in[2 * (m + i) + 1];                               \
          }                                                                   \
        OUT_RUN (r, e, o, c, out + m);                                        \
        m += c;                                                               \
      }                                                                       \
  }                                                                           \
                                                                              \
  static inline void pfx##_pairs (STATE_T *r, const IN_T *in, size_t n,       \
                                  float _Complex *out)                        \
  {                                                                           \
    if (n >= DP_HB_RUN_MIN && r->num_taps <= DP_HB_TAPS_MAX)                  \
      {                                                                       \
        pfx##_blocks (r, in, n, out);                                         \
        return;                                                               \
      }                                                                       \
    /* Pairs that fit the rings beside the window of the first of them. */    \
    const size_t fit = r->even_cap - r->num_taps + 1;                         \
    for (size_t m = 0; m < n;)                                                \
      {                                                                       \
        const size_t c = n - m < fit ? n - m : fit;                           \
        for (size_t i = m; i < m + c; i++)                                    \
          pfx##_push (r, in[2 * i], in[2 * i + 1]);                           \
        OUT_RUN (r, &r->even_buf[r->even_head], &r->odd_buf[r->odd_head], c,  \
                 out + m);                                                    \
        m += c;                                                               \
      }                                                                       \
  }

#endif /* DP_HBDECIM_PRIVATE_H */
```


