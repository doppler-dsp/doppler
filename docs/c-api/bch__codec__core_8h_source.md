

# File bch\_codec\_core.h

[**File List**](files.md) **>** [**bch\_codec**](dir_f032c55a614eea04d088b91bfe73516f.md) **>** [**bch\_codec\_core.h**](bch__codec__core_8h.md)

[Go to the documentation of this file](bch__codec__core_8h.md)


```C++

#ifndef DP_BCH_CODEC_CORE_H
#define DP_BCH_CODEC_CORE_H

#include "doppler/bch/bch_core.h"
#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"

#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
  dp_bch_t bch;     
  bool     correct; 
  /*<<property_struct_fields>>*/
} dp_bch_codec_state_t;

dp_bch_codec_state_t *dp_bch_codec_create (uint32_t n, uint32_t poly,
                                           uint32_t invert, uint32_t filler,
                                           bool correct);

#define DP_BCH_CODEC_HAMMING_PARITY_MIN 3u

#define DP_BCH_CODEC_HAMMING_PARITY_MAX 31u

dp_bch_codec_state_t *dp_bch_codec_create_hamming (uint32_t parity,
                                                   uint32_t n, bool correct);

void dp_bch_codec_destroy (dp_bch_codec_state_t *state);

size_t dp_bch_codec_encode_max_out (dp_bch_codec_state_t *state, size_t n_in);

size_t dp_bch_codec_encode (dp_bch_codec_state_t *state, const uint8_t *in,
                            size_t n_in, uint8_t *out, size_t max_out);

int dp_bch_codec_decode (dp_bch_codec_state_t *state, uint8_t *codeword,
                         size_t codeword_len);

int dp_bch_codec_syndrome (dp_bch_codec_state_t *state,
                           const uint8_t *codeword, size_t codeword_len);

size_t dp_bch_codec_get_n (const dp_bch_codec_state_t *state);

size_t dp_bch_codec_get_k (const dp_bch_codec_state_t *state);

size_t dp_bch_codec_get_length (const dp_bch_codec_state_t *state);

bool dp_bch_codec_get_correct (const dp_bch_codec_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* DP_BCH_CODEC_CORE_H */
```


