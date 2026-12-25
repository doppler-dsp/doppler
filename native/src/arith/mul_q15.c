/*
 * mul_q15.c — arith module-level function.
 */
#include "doppler/arith/arith_core.h"

void
dp_mul_q15 (const int16_t *a, size_t a_len, const int16_t *b, size_t b_len,
            int16_t *out)
{
  size_t n = a_len < b_len ? a_len : b_len;
  for (size_t i = 0; i < n; i++)
    {
      int32_t p = (int32_t)a[i] * b[i] + (1 << 14);
      out[i]    = dp_sat16 (p >> 15);
    }
}
