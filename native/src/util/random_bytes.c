/*
 * random_bytes.c — util module-level function.
 */
#include "doppler/dp_splitmix64_private.h"
#include "doppler/util/util_core.h"

void
dp_random_bytes (size_t n, uint64_t seed, uint8_t *out)
{
  /* The seed is hashed once before the walk. Walked from as it is, seed s
     would give the very words that awgn fills its state with for s. */
  uint64_t state = dp_splitmix64 (&seed);
  for (size_t i = 0; i < n;)
    {
      /* Byte by byte, low first: the same on either byte order. */
      uint64_t word = dp_splitmix64 (&state);
      for (int k = 0; k < 8 && i < n; k++, word >>= 8)
        out[i++] = (uint8_t)word;
    }
}
