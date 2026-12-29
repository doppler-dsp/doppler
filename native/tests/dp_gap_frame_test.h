/**
 * @file dp_gap_frame_test.h
 * @brief A frame that opens with a gap of a given length, for a test of what
 *        the async receivers do with the gap alone.
 *
 * The receivers take their code-only window from their frame. A test of the
 * window's length needs a frame of that gap and of nothing else in
 * particular: this is the CCSDS 415 one with another gap.
 *
 * @code
 * #include "dp_gap_frame_test.h"
 *
 * rx = dp_async_dsss_receiver_create (..., dp_gap_frame (0.02, 2700.0), ...);
 * @endcode
 */
#ifndef DP_GAP_FRAME_TEST_H
#define DP_GAP_FRAME_TEST_H

#include "doppler/ccsds/ccsds_415_frame.h"
#include "dp_test.h"

#include <math.h>
#include <stddef.h>

/**
 * @brief The frame of a gap that lasts @p seconds at @p symbol_rate.
 *
 * @param seconds      how long the signal is code alone; 0 for no frame.
 * @param symbol_rate  symbols a second.
 * @return the description, or NULL for no gap. It is replaced by the next
 *         call: a create copies it.
 */
static inline const dp_wfm_frame_desc_t *
dp_gap_frame (double seconds, double symbol_rate)
{
  static dp_ccsds_415_frame_t f;
  dp_ccsds_415_frame_cfg_t    cfg = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  if (!(seconds > 0.0))
    return NULL;
  /* up: a gap no shorter than asked, whatever the product rounds to */
  cfg.gap_sym     = (size_t)ceil (seconds * symbol_rate - 1e-9);
  const char *why = NULL;
  if (dp_ccsds_415_frame_desc (&f, &cfg, 1, &why) != 0)
    {
      printf ("dp_gap_frame: %s\n", why ? why : "refused");
      abort ();
    }
  return &f.desc;
}

#endif /* DP_GAP_FRAME_TEST_H */
