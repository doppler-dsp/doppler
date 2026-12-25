

# File ccsds\_tm.h

[**File List**](files.md) **>** [**ccsds\_tm**](dir_755172a25247ef56b5f4144aad408377.md) **>** [**ccsds\_tm.h**](ccsds__tm_8h.md)

[Go to the documentation of this file](ccsds__tm_8h.md)


```C++

#ifndef DP_CCSDS_TM_H
#define DP_CCSDS_TM_H

#include "doppler/clib_common.h"
#include "doppler/conv/conv_core.h"
#include "doppler/dp_syncword.h"
#include "doppler/viterbi/viterbi_core.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_CCSDS_TM_ASM 0x1ACFFC1DuL

#define DP_CCSDS_TM_ASM_BITS 32

  typedef struct
  {
    uint32_t taps;   
    uint32_t seed;   
    unsigned stages; 
    size_t   period; 
  } dp_ccsds_tm_rand_t;

  extern const dp_ccsds_tm_rand_t dp_CCSDS_TM_RAND;

  extern const dp_ccsds_tm_rand_t dp_CCSDS_TM_RAND_LEGACY;

#define DP_CCSDS_TM_RAND_PERIOD 131071

  typedef struct
  {
    uint32_t reg;    
    uint32_t taps;   
    unsigned stages; 
  } dp_ccsds_tm_rand_state_t;

  int dp_ccsds_tm_rand_init (dp_ccsds_tm_rand_state_t *s,
                             const dp_ccsds_tm_rand_t *r);

  uint8_t dp_ccsds_tm_rand_step (dp_ccsds_tm_rand_state_t *s);

#define DP_CCSDS_TM_CONV_K 7

  void dp_ccsds_tm_asm_bits (uint8_t *out);

  typedef dp_syncword_hit_t dp_ccsds_tm_asm_hit_t;

  int dp_ccsds_tm_asm_find (const uint8_t *bits, size_t n_bits,
                          unsigned max_errors, dp_ccsds_tm_asm_hit_t *hit);

  void dp_ccsds_tm_randomise (uint8_t *bits, size_t n);

  int dp_ccsds_tm_randomise_with (const dp_ccsds_tm_rand_t *r, uint8_t *bits,
                                  size_t n);

  const dp_ccsds_tm_rand_t *dp_ccsds_tm_rand_select (unsigned which);

  extern const dp_conv_code_t dp_CCSDS_TM_CONV;

  static inline size_t
  dp_ccsds_tm_conv_max_out (size_t n)
  {
    return 2u * n;
  }

  void dp_ccsds_tm_rand_seq (uint8_t *out, size_t n);

  int dp_ccsds_tm_rand_seq_with (const dp_ccsds_tm_rand_t *r, uint8_t *out,
                                 size_t n);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_TM_H */
```


