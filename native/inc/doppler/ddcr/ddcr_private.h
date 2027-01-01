/**
 * @file ddcr_private.h
 * @brief A Ddcr's pushes by blocks, at controls that stand still.
 *
 * Kept out of ddcr_core.h because the one caller is MpskReceiver, in C, as
 * ddc_private.h is. A `_private.h` is not exported from the shared library
 * (check_installed_headers.py), and a public header must not include it.
 */
#ifndef DP_DDCR_PRIVATE_H
#define DP_DDCR_PRIVATE_H

#include "doppler/ddcr/ddcr_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief dp_ddcr_execute_ctrl_push() on one sample after another, at one pair
 *        of controls, and no further than the @p k-th output: the same outputs
 *        and the same state. dp__ddc_push_until() for a real input.
 *
 * @param s          Must be non-NULL, its converter's last stage a resampler.
 * @param x          The samples.
 * @param n          As dp__ddc_push_until().
 * @param k          As dp__ddc_push_until().
 * @param rate_ctrl  As dp_ddcr_execute_ctrl_push().
 * @param freq_ctrl  As dp_ddcr_execute_ctrl_push().
 * @param mix        Scratch for n / 2 + 1 samples.
 * @param out        Terminal outputs.
 * @param max_out    Capacity of @p out. Must be room for all of them.
 * @return Number of terminal outputs written.
 */
size_t dp__ddcr_push_until (dp_ddcr_state_t *s, const float *x, size_t *n,
                            size_t k, double rate_ctrl, double freq_ctrl,
                            float _Complex *mix, float _Complex *out,
                            size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* DP_DDCR_PRIVATE_H */
