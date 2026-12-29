

# File bch\_core.h

[**File List**](files.md) **>** [**bch**](dir_44016781fe1246283b85f718d7b0c64b.md) **>** [**bch\_core.h**](bch__core_8h.md)

[Go to the documentation of this file](bch__core_8h.md)


```C++

#ifndef DP_BCH_CORE_H
#define DP_BCH_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct
  {
    unsigned n;      
    uint32_t poly;   
    uint32_t invert; 
    unsigned filler; 
  } dp_bch_code_t;

  typedef struct
  {
    dp_bch_code_t code;   
    unsigned      parity; 
    unsigned      k;      
    size_t        len;    
  } dp_bch_t;

  int dp_bch_init (dp_bch_t *bch, const dp_bch_code_t *c);

  void dp_bch_encode (const dp_bch_t *bch, const uint8_t *info,
                      uint8_t *check);

  uint32_t dp_bch_syndrome (const dp_bch_t *bch, const uint8_t *word);

  int dp_bch_decode (const dp_bch_t *bch, uint8_t *word, int correct);

#ifdef __cplusplus
}
#endif

#endif /* DP_BCH_CORE_H */
```


