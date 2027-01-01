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

/**
 * @brief dp_ddc_execute_ctrl_push() on one sample after another, at one pair
 *        of controls, and no further than the @p k-th output: the same outputs
 *        and the same state.
 *
 * For an owner whose controls stand still between two outputs.
 *
 * @param s          Must be non-NULL, its converter's last stage a resampler.
 * @param x          The samples.
 * @param n          How many there are, 1 or more; on return, how many were
 *                   taken, 1 or more. Fewer than there were does not say that
 *                   the k-th output has come: the count returned does.
 * @param k          Which output to stop after, 1 for the next. What else the
 *                   input it comes on gives is written too.
 * @param rate_ctrl  As dp_ddc_execute_ctrl_push().
 * @param freq_ctrl  As dp_ddc_execute_ctrl_push().
 * @param mix        Scratch for @p n samples.
 * @param out        Terminal outputs.
 * @param max_out    Capacity of @p out. Must be room for all of them.
 * @return Number of terminal outputs written.
 */
size_t dp__ddc_push_until (dp_ddc_state_t *s, const float _Complex *x,
                           size_t *n, size_t k, double rate_ctrl,
                           double freq_ctrl, float _Complex *mix,
                           float _Complex *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* DP_DDC_PRIVATE_H */
