/**
 * @file dll_private.h
 * @brief dp_dll_steps(), saying also where its partials closed.
 *
 * For an object that runs a Dll inside itself and has to say on which of its
 * own input samples something was observed. Not public API: nothing here is
 * exported or promised.
 */
#ifndef DP_DLL_PRIVATE_H
#define DP_DLL_PRIVATE_H

#include "doppler/dll/dll_core.h"

/**
 * @brief dp_dll_steps(), and the input sample each output closed on.
 *
 * The same kernel and the same outputs. An epoch's partials come out together,
 * when it closes, so all but the last closed before the sample they came out
 * on, and maybe in an earlier call.
 *
 * @param state    Must be non-NULL.
 * @param x        Input samples.
 * @param x_len    Their count.
 * @param out      Outputs, as dp_dll_steps().
 * @param at       For each output the sample of @p x it closed on, below 0 for
 *                 one of an earlier call: -1 is the last sample of the call
 *                 before. Never falling. NULL for none.
 * @param max_out  Capacity of @p out and @p at.
 * @return Outputs written.
 */
size_t dp__dll_steps_at (dp_dll_state_t *state, const float _Complex *x,
                         size_t x_len, float _Complex *out, int64_t *at,
                         size_t max_out);

#endif /* DP_DLL_PRIVATE_H */
