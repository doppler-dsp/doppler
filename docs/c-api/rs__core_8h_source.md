

# File rs\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**rs**](dir_947c1c4c0fb4d4a4d0adf0ec99900cc5.md) **>** [**rs\_core.h**](rs__core_8h.md)

[Go to the documentation of this file](rs__core_8h.md)


```C++

#ifndef DP_RS_CORE_H
#define DP_RS_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define DP_RS_SYMBOL_BITS_MAX 8

#define DP_RS_NROOTS_MAX 64

#define DP_RS_N_MAX 255

  typedef struct
  {
    unsigned symbol_bits; 
    uint16_t field_poly;  
    unsigned nroots;      
    unsigned first_root;  
    unsigned root_stride; 
  } dp_rs_code_t;

  typedef struct
  {
    dp_rs_code_t code; 
    unsigned  n;                  
    unsigned  k;                  
    unsigned  e;                  
    uint8_t   exp[2 * DP_RS_N_MAX];  
    uint8_t   log[DP_RS_N_MAX + 1];  
    uint8_t   gen[DP_RS_NROOTS_MAX + 1]; 
  } dp_rs_t;

  int dp_rs_code_valid (const dp_rs_code_t *c);

  int dp_rs_init (dp_rs_t *rs, const dp_rs_code_t *c);

  const uint8_t *dp_rs_generator (const dp_rs_t *rs);

  void dp_rs_encode (const dp_rs_t *rs, const uint8_t *info, uint8_t *parity);

  void dp_rs_syndromes (const dp_rs_t *rs, const uint8_t *codeword,
                        uint8_t *syn);

  int dp_rs_codeword_ok (const dp_rs_t *rs, const uint8_t *codeword);

  int dp_rs_decode (const dp_rs_t *rs, uint8_t *codeword);

#ifdef __cplusplus
}
#endif

#endif /* DP_RS_CORE_H */
```


