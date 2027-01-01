/**
 * @file resamp_private.h
 * @brief Whether a resampler's control port owes an output.
 *
 * Kept out of resamp_core.h because its users are the resampler and the
 * converter built on it, in C. A `_private.h` is not exported from the
 * shared library (check_installed_headers.py), and a public header must not
 * include it.
 */
#ifndef DP_RESAMP_PRIVATE_H
#define DP_RESAMP_PRIVATE_H

#include "doppler/resamp/resamp_core.h"

#include <stdint.h>

/** The `consumed` of a resampler whose last call was a push. No block has
 *  this length. */
#define DP__RESAMP_PUSHED SIZE_MAX

/**
 * @brief Whether an output that had no room is still to come.
 *
 * The push form always takes its sample. One whose outputs do not all fit is
 * loaded ahead of them, and they then come from a filter that has moved on:
 * late, and wrong. One is owed while more samples are loaded ahead than the
 * next output still waits for.
 *
 * @param s  Must be non-NULL.
 * @return 1 if an output is owed, else 0.
 */
static inline int
dp__resamp_owes (const dp_resamp_state_t *s)
{
  return s->ctrl_ahead > s->ctrl_debt;
}

/**
 * @brief The pushes until the @p k-th output from here, that one's included.
 *
 * With @p ctrl on every one of them, the k-th output comes from that push and
 * from none before. Where a push has no room for all its outputs, they come
 * later than this says, never sooner.
 *
 * @param s     Must be non-NULL.
 * @param k     Which output, 1 for the next.
 * @param ctrl  As dp_resamp_execute_ctrl_push().
 * @return The count, 1 or more.
 */
size_t dp__resamp_pushes_until (const dp_resamp_state_t *s, size_t k,
                                double ctrl);

#endif /* DP_RESAMP_PRIVATE_H */
