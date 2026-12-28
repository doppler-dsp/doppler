/**
 * @file mpsk_receiver_private.h
 * @brief MpskReceiver's steps() with each symbol's strobe time.
 *
 * Kept out of mpsk_receiver_core.h because its one caller is
 * AsyncDsssReceiver's strobe-time probe (doppler#3177), in C. The same
 * time on a standalone MpskReceiver's telemetry is doppler#3564. A
 * `_private.h` is not exported from the shared library
 * (check_installed_headers.py), and a public header must not include it.
 */
#ifndef DP_MPSK_RECEIVER_PRIVATE_H
#define DP_MPSK_RECEIVER_PRIVATE_H

#include "doppler/mpsk_receiver/mpsk_receiver_core.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief dp_mpsk_receiver_steps(), also returning where each symbol's
 *        strobe sits on the input clock.
 *
 * The symbols, and everything the call does to the loops and their
 * telemetry, are dp_mpsk_receiver_steps()'s bit for bit: both are the one
 * steps body, this with its `at` and steps() with a literal NULL, through
 * the same push and the one fold. `_test_strobes_change_nothing`
 * (test_async_dsss_receiver_core.c) holds that through the one caller: its
 * symbols and records are byte-identical with and without this path.
 *
 * Beside each `out[k]`, `at[k]` is the input-sample time of its strobe's
 * CONTENT, relative to @p x[0]: the terminal resampler's tick (its newest
 * loaded sample plus the accumulator's fraction), carried through the
 * decimation ahead of it, less the cascade's group delay
 * (dp__RateConverter_pos_to_input()). So it is where in the input stream
 * the decided symbol's energy sits, not when it was computed, and it moves
 * with everything the timing loop has steered. An I&D symbol's content is
 * its centre: a strobe on time reads half a symbol past the symbol's first
 * sample.
 *
 * The complex face only, as dp_mpsk_receiver_steps(): the real face
 * (dp_mpsk_receiver_create_real(), dp_mpsk_receiver_steps_real()) has an R2C
 * stage this does not place yet (doppler#3564).
 *
 * @param state    Must be non-NULL.
 * @param x        Input samples.
 * @param x_len    Their count.
 * @param out      Symbols, as dp_mpsk_receiver_steps().
 * @param at       Their strobe times, parallel to @p out. Must be non-NULL.
 * @param max_out  Capacity of @p out and @p at.
 * @return Number of symbols written.
 */
size_t dp__mpsk_receiver_steps_at (dp_mpsk_receiver_state_t *state,
                                   const float _Complex *x, size_t x_len,
                                   float _Complex *out, double *at,
                                   size_t max_out);

/**
 * @brief dp_mpsk_receiver_create() with the timing detector chosen.
 *
 * The public creates build the Gardner detector, and the public face has no
 * `ted`: its one DTTL user is
 * AsyncDsssReceiver, which passes DP_RATESYNC_TED_DTTL here and exposes no
 * knob of its own, and a knob nobody is asked to turn is not built. Adding
 * it is a trailing `ted` init param on BOTH flavors' tomls
 * (objects/mpsk_receiver.toml and the real flavor's), so the two faces stay
 * one declaration.
 *
 * DTTL decides each rail by its sign: the nearest decision for BPSK and
 * QPSK, so @p m = 2 and @p m = 4 are built with it, and not for 8PSK, so
 * DTTL at @p m = 8 is refused (returns NULL). At @p m = 2 the DTTL built is
 * the in-phase one (DP_RATESYNC_TED_DTTL_INPHASE): the carrier loop puts BPSK
 * on the real rail, and the other rail's noise would only be added. The
 * detector is packed in the
 * timing loop's state blob as a reject key: a blob from a receiver on the
 * other detector is refused by set_state().
 *
 * @param m               As dp_mpsk_receiver_create(); 8 is refused with
 *                        DP_RATESYNC_TED_DTTL.
 * @param sps             As dp_mpsk_receiver_create().
 * @param m_out           As dp_mpsk_receiver_create().
 * @param pulse           As dp_mpsk_receiver_create().
 * @param rrc_beta        As dp_mpsk_receiver_create().
 * @param rrc_span        As dp_mpsk_receiver_create().
 * @param bn_carrier      As dp_mpsk_receiver_create().
 * @param zeta            As dp_mpsk_receiver_create().
 * @param bn_timing       As dp_mpsk_receiver_create().
 * @param lock_thresh     As dp_mpsk_receiver_create().
 * @param init_norm_freq  As dp_mpsk_receiver_create().
 * @param differential    As dp_mpsk_receiver_create().
 * @param num_phases      As dp_mpsk_receiver_create().
 * @param agc             As dp_mpsk_receiver_create().
 * @param bn_agc_ratio    As dp_mpsk_receiver_create().
 * @param ted             DP_RATESYNC_TED_GARDNER or DP_RATESYNC_TED_DTTL;
 *                        anything else is refused (returns NULL).
 * @return As dp_mpsk_receiver_create(), or NULL on a refusal above.
 */
dp_mpsk_receiver_state_t *dp__mpsk_receiver_create_ted (
    int m, double sps, size_t m_out, int pulse, double rrc_beta,
    int rrc_span, double bn_carrier, double zeta, double bn_timing,
    double lock_thresh, double init_norm_freq, int differential,
    size_t num_phases, int agc, double bn_agc_ratio, int ted);

/**
 * @brief Decide the carrier lock on blocks of symbols, for a composer that
 *        sizes it.
 *
 * dp_mpsk_receiver_get_lock() is then the last block's ratio of sums of
 * `I^2 - Q^2` over `I^2 + Q^2` (dp_carrier_nda_block_step()), and the lock
 * detector takes one look a block, against the exact threshold at @p pfa
 * both ways. The default is the EMA of the per-symbol statistic. The length
 * is a reject key in the state blob. Its one caller is AsyncDsssReceiver
 * (doppler#4040), so there is no public knob.
 *
 * @param state   Must be non-NULL; BPSK only.
 * @param len     Symbols a block, 2 to DP_CARRIER_NDA_BLOCK_MAX_LEN.
 * @param pfa     A block's false-alarm rate on noise, in (0, 0.5).
 * @param n_up    Blocks in a row over it to declare, >= 1.
 * @param n_down  Blocks in a row under it to drop, >= 1.
 * @return DP_OK, or DP_ERR_INVALID with nothing changed.
 */
int dp__mpsk_receiver_set_block_lock (dp_mpsk_receiver_state_t *state,
                                      uint32_t len, double pfa, uint32_t n_up,
                                      uint32_t n_down);

#ifdef __cplusplus
}
#endif

#endif /* DP_MPSK_RECEIVER_PRIVATE_H */
