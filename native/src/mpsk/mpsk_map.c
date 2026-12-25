/*
 * mpsk_map.c — mpsk module-level function.
 *
 * Element-wise Gray-label -> constellation-point map (the transmit inverse of
 * mpsk_demap). Logic lives in the mpsk_core.h inline helpers; this is the
 * loop.
 */
#include "doppler/mpsk/mpsk_core.h"

void
dp_mpsk_map (const uint8_t *sym, size_t sym_len, float _Complex *out, int m)
{
  for (size_t i = 0; i < sym_len; i++)
    out[i] = dp_mpsk_constellation (sym[i], m);
}
