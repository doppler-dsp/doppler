/*
 * ccsds415_point.c — ccsds module-level function.
 */
#include "doppler/ccsds/ccsds_core.h"

#include "doppler/ccsds/ccsds_415.h"

/* The Python face of the 415.1-B-1 point's numbers: a thin alias over the
   point's own function, as dp_ccsds415_scene() is over
   dp_ccsds_415_scene(). */
dp_ccsds_415_point_t
dp_ccsds415_point (double fc, double sample_rate, double symbol_rate)
{
  return dp_ccsds_415_point (fc, sample_rate, symbol_rate);
}
