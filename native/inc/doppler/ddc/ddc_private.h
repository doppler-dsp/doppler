/**
 * @file ddc_private.h
 * @brief A DDC's push with each output's place on the cascade's input.
 *
 * Kept out of ddc_core.h because its one caller is MpskReceiver's strobe
 * time (doppler#3177), in C. A `_private.h` is not exported from the shared
 * library (check_installed_headers.py), and a public header must not
 * include it.
 */
#ifndef DP_DDC_PRIVATE_H
#define DP_DDC_PRIVATE_H

#include "doppler/ddc/ddc_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief dp_ddc_execute_ctrl_push_tap2() with no taps, also returning each
 *        output's place.
 *
 * The mix and the cascade's call are the tap form's, so `out` is bit for
 * bit its output from the same state and input. `pos[j]` is
 * dp__RateConverter_execute_ctrl_push_pos()'s: the tick's place in
 * terminal-stage inputs, relative to the one this sample offers it. The
 * mix adds no delay, so dp__RateConverter_pos_to_input() on the DDC's
 * converter puts it on this DDC's input clock.
 *
 * @param s          Must be non-NULL.
 * @param x          One input sample.
 * @param rate_ctrl  As dp_ddc_execute_ctrl_push_tap2().
 * @param freq_ctrl  As dp_ddc_execute_ctrl_push_tap2().
 * @param out        Terminal outputs.
 * @param pos        Their places, parallel to @p out. Must be non-NULL.
 * @param max_out    Capacity of @p out and @p pos.
 * @return Number of terminal outputs written.
 */
size_t dp__ddc_execute_ctrl_push_pos (dp_ddc_state_t *s, float _Complex x,
                                      double rate_ctrl, double freq_ctrl,
                                      float _Complex *out, double *pos,
                                      size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* DP_DDC_PRIVATE_H */
