

# File dp\_format.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_format.h**](dp__format_8h.md)

[Go to the documentation of this file](dp__format_8h.md)


```C++

#ifndef DP_FORMAT_H
#define DP_FORMAT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_FMT(mode, type)                                                    \
  ((uint16_t)((uint16_t)(unsigned char)(mode)                                 \
              | ((uint16_t)(unsigned char)(type) << 8)))

  typedef enum
  {
    DP_CI8  = DP_FMT ('C', 'B'), 
    DP_CI16 = DP_FMT ('C', 'I'), 
    DP_CI32 = DP_FMT ('C', 'L'), 
    DP_CF32 = DP_FMT ('C', 'F'), 
    DP_CF64 = DP_FMT ('C', 'D'), 
    DP_SI8  = DP_FMT ('S', 'B'), 
    DP_SI16 = DP_FMT ('S', 'I'), 
    DP_SI32 = DP_FMT ('S', 'L'), 
    DP_SF32 = DP_FMT ('S', 'F'), 
    DP_SF64 = DP_FMT ('S', 'D'), 
  } dp_sample_type_t;

  static inline size_t
  dp_format_size (dp_sample_type_t type)
  {
    switch (type)
      {
      case DP_CI8:
        return 2u * sizeof (int8_t);
      case DP_CI16:
        return 2u * sizeof (int16_t);
      case DP_CI32:
        return 2u * sizeof (int32_t);
      case DP_CF32:
        return 2u * sizeof (float);
      case DP_CF64:
        return 2u * sizeof (double);
      case DP_SI8:
        return sizeof (int8_t);
      case DP_SI16:
        return sizeof (int16_t);
      case DP_SI32:
        return sizeof (int32_t);
      case DP_SF32:
        return sizeof (float);
      case DP_SF64:
        return sizeof (double);
      default:
        return 0u;
      }
  }

  static inline unsigned
  dp_format_components (dp_sample_type_t type)
  {
    if (dp_format_size (type) == 0u)
      return 0u;
    return ((unsigned)type & 0xFFu) == (unsigned char)'S' ? 1u : 2u;
  }

  static inline double
  dp_format_full_scale (dp_sample_type_t type)
  {
    switch (type)
      {
      case DP_CI8:
        return 128.0;
      case DP_CI16:
        return 32768.0;
      case DP_CI32:
        return 2147483648.0;
      case DP_CF32:
      case DP_CF64:
        return 1.0;
      case DP_SI8:
        return 128.0;
      case DP_SI16:
        return 32768.0;
      case DP_SI32:
        return 2147483648.0;
      case DP_SF32:
      case DP_SF64:
        return 1.0;
      default:
        return 0.0;
      }
  }

  static inline int
  dp_format_is_valid (dp_sample_type_t type)
  {
    return dp_format_size (type) != 0u;
  }

  static inline void
  dp_format_chars (dp_sample_type_t type, char out[2])
  {
    out[0] = (char)((uint16_t)type & 0xFFu);
    out[1] = (char)(((uint16_t)type >> 8) & 0xFFu);
  }

#ifdef __cplusplus
}
#endif

#endif /* DP_FORMAT_H */
```


