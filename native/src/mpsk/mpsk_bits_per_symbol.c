/*
 * mpsk_bits_per_symbol.c — mpsk module-level function.
 *
 * Thin Python-facing wrapper over the mpsk_core.h inline dp_mpsk_bps():
 * log2(M).
 */
#include "doppler/mpsk/mpsk_core.h"

int
dp_mpsk_bits_per_symbol (int m)
{
  return dp_mpsk_bps (m);
}
