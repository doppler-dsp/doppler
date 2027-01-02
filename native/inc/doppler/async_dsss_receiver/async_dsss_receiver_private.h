/**
 * @file async_dsss_receiver_private.h
 * @brief A receiver's roles inside an AsyncDsssPool: pooled (idle until
 *        seeded) and search-only (the controller's one search).
 *
 * The pool's plumbing (docs/design/async-dsss-receiver.md §5, §6), kept
 * out of async_dsss_receiver_core.h so the receiver's documented API does
 * not carry them. They are still exported: this header sits under
 * native/inc, so it is installed and its symbols are in
 * cmake/public-symbols.txt, which is what lets the pool, a separate
 * component, link to them. No caller is promised them; the pool is the one
 * user, and it sets both at create. Both values still
 * travel in the receiver's blob (v15) -- a pooled receiver restores pooled
 * and idle, a search restores its pick count -- pinned by
 * test_async_dsss_receiver_core's round trip.
 */
#ifndef DP_ASYNC_DSSS_RECEIVER_PRIVATE_H
#define DP_ASYNC_DSSS_RECEIVER_PRIVATE_H

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/correlator/correlator_core.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief dp_async_dsss_receiver_create() without its last step, the one
 *        use of the search's memory: for a receiver that will not search.
 *
 * A pool's receivers idle until the controller seeds them, so their search's
 * memory stays unused, and costs neither time at create nor resident memory
 * (doppler#4048). The receiver is otherwise the same one, bit for bit; if
 * it does search, its first dwell pays for the memory's first use.
 *
 * Every parameter is dp_async_dsss_receiver_create()'s of the same name.
 *
 * @param code,code_len           The code and its length, chips.
 * @param chip_rate,symbol_rate,sample_rate  The rates, Hz.
 * @param m                       PSK order.
 * @param cn0_dbhz,pfa,pd         The design point.
 * @param doppler_uncertainty     Half the searched span, Hz.
 * @param segments,sps            The tracking chain's grid.
 * @param differential            Differential demap.
 * @param refine_max_error_db,refine_samples_per_symbol  The refine's.
 * @param refine_design_margin_db,refine_n_fft,refine_zero_pad  The refine's.
 * @param refine_sequential,refine_max_n_blocks  The refine's.
 * @param carrier_freq_hz         The carrier, Hz; 0 for none.
 * @param fade_hold_s,reacquire  The release rule.
 * @param frame                   What a frame looks like; NULL for none.
 * @param doppler_rate            The Doppler rate bound, Hz/s.
 * @param refine                  Refine before tracking.
 * @param max_errors,target_errors,conf  The frame reader's; -1, 0 and 0
 *                                leave them alone.
 * @param why                     Set to the refusal's sentence where there is
 *                                one; may be NULL.
 * @return The receiver, or NULL where dp_async_dsss_receiver_create()
 *         refuses.
 */
dp_async_dsss_receiver_state_t *dp__async_dsss_receiver_create_cold (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double fade_hold_s, bool reacquire,
    const dp_wfm_frame_desc_t *frame, double doppler_rate, bool refine,
    int max_errors, size_t target_errors, double conf, const char **why);

/**
 * @brief Say which frame the signal carries, for the receiver to read.
 *
 * For the creates, before the first sample: it replaces the reader and its
 * counts.
 *
 * @param state          Must be non-NULL.
 * @param frame          The description; copied. NULL reads no frames.
 * @param max_errors     dp_frame_reader_create()'s.
 * @param target_errors  dp_frame_reader_create()'s.
 * @param conf           dp_frame_reader_create()'s.
 * @param why            On refusal, receives a static sentence; may be NULL.
 * @return `DP_OK`, or `DP_ERR_INVALID` with @p why set and nothing changed: a
 *         last stage that is a convolutional code, or what
 *         dp_frame_reader_create() refuses.
 */
int dp__async_dsss_receiver_set_frame (dp_async_dsss_receiver_state_t *state,
                                       const dp_wfm_frame_desc_t      *frame,
                                       int max_errors, size_t target_errors,
                                       double conf, const char **why);

/**
 * @brief Drop the frame rows gathered so far, and from now on keep those of
 *        every steps() until the next call of this one.
 *
 * The pool steps a receiver many times in one push, and gives out the frames
 * of the whole push.
 *
 * @param state  Must be non-NULL. With no frame this does nothing.
 */
void dp__async_dsss_receiver_gather_frames (
    dp_async_dsss_receiver_state_t *state);

/**
 * @brief The receiver's own frame reader, for a live view to list its frames.
 * @param state  Must be non-NULL.
 * @return It, or NULL when the receiver was built with no frame.
 */
const dp_frame_reader_state_t *
dp__async_dsss_receiver_reader (const dp_async_dsss_receiver_state_t *state);

/**
 * @brief dp_async_dsss_receiver_reset(), with the frames kept: the rows not
 *        yet dropped and the counts. A frame under way counts as bad.
 *
 * For the pool, which lets go of a receiver's signal while the stream, and
 * the counts over it, go on.
 *
 * @param state  Must be non-NULL.
 */
void dp__async_dsss_receiver_release (dp_async_dsss_receiver_state_t *state);

/**
 * @brief dp_async_dsss_receiver_end(), with the last samples of the input
 *        still to come and the frame rows kept.
 *
 * For the pool, which holds back samples until it has a group of them. Their
 * symbols go to nobody but the frames, and no telemetry record is written.
 *
 * @param state  Must be non-NULL.
 * @param x      The last input samples; may be NULL when @p x_len is 0.
 * @param x_len  How many.
 */
void dp__async_dsss_receiver_end_after (dp_async_dsss_receiver_state_t *state,
                                        const float _Complex *x, size_t x_len);

/**
 * @brief Make a receiver a pooled one: while it holds nothing it is idle
 *        (DP_ASYNC_DSSS_RX_IDLE), consuming samples without searching, until
 *        a controller seeds it (docs/design/async-dsss-receiver.md §6).
 *
 * A pool's receivers do not search for themselves: the controller's one
 * search finds the signals and seed() hands each to an idle receiver
 * (§5). Pooled, reset() and a release with `reacquire` return the
 * receiver to idle instead of to its own search, and seed() is taken
 * while idle as while searching. Turning it on while searching goes
 * idle at once; turning it off while idle restarts the search. A
 * receiver that holds a signal keeps it either way.
 *
 * @param state  Must be non-NULL.
 * @param on     Pooled or not.
 * @return `DP_OK`.
 */
int dp_async_dsss_receiver_set_pooled (dp_async_dsss_receiver_state_t *state,
                                       bool on);

/**
 * @brief Make a receiver a controller's search: each dwell's pick runs
 *        for ranks 0 … @p n_picks - 1 and the survivors are kept for
 *        take_picks(), and the receiver never seeds itself.
 *
 * The pool's one search (docs/design/async-dsss-receiver.md §5) is a
 * receiver in this mode, fed the same samples as the pool's receivers.
 * A dwell that decides inside a call runs the pick of §7.2 once per rank
 * against the exclusions (set_exclusions(), read at the call's first
 * sample and carried forward with it), and each surviving peak is kept
 * with its code phase carried to the sample after the call: the phase
 * seed() wants on a receiver fed the same call. A peak outside the seed
 * domain is counted in `refused_hits`, as a normal receiver counts it.
 * Picks accumulate, up to DP_ASYNC_DSSS_RX_MAX_PEAKS, until taken. 0 is a
 * normal receiver again, its waiting picks dropped.
 *
 * @param state    Must be non-NULL.
 * @param n_picks  Ranks a dwell reports, at most DP_ASYNC_DSSS_RX_MAX_PEAKS;
 *                 0 = off.
 * @return `DP_OK`, or `DP_ERR_INVALID` (nothing changes) past the cap.
 */
int dp_async_dsss_receiver_set_search_only (
    dp_async_dsss_receiver_state_t *state, size_t n_picks);

/**
 * @brief Would a call of @p x_len samples end a dwell of the receiver's
 *        search? The pool runs its search before the receivers in that call,
 *        and beside them in every other.
 *
 * @param state  Must be non-NULL.
 * @param x_len  Input samples the call would be given.
 * @return 1 or 0; 0 when the receiver is not searching.
 */
int dp__async_dsss_receiver_dwell_ends_in (
    const dp_async_dsss_receiver_state_t *state, size_t x_len);

/**
 * @brief Is a peak no more than the sidelobes of the stronger ones: the
 *        pick's second rule (doppler#2554), exported for its test.
 *
 * True when the statistic of @p cand exceeds what the emitters' sidelobes can
 * read at its cell by no more than @p gate. It reads as few of their exact
 * ratios as the verdict takes, and the verdict is the one all of them give.
 *
 * @param state  Must be non-NULL.
 * @param cand   The peak.
 * @param em     The emitters found so far, @p n of them.
 * @param stat   Each one's statistic on its own lag.
 * @param n      At most DP_ASYNC_DSSS_RX_MAX_PEAKS; 0 leaves the gate alone.
 * @param gate   The search's gate, as a statistic.
 * @return true when the peak is to be dropped as a sidelobe.
 */
bool dp__async_dsss_receiver_is_sidelobe (
    const dp_async_dsss_receiver_state_t *state,
    const dp_correlator_hit_t *cand, const dp_correlator_hit_t *const *em,
    const double *stat, size_t n, double gate);

/**
 * @brief Take a search-only receiver's waiting picks, in the order their
 *        dwells found them (each dwell's strongest first), and clear them.
 *
 * A pick waits until taken. Taken calls after the one that found it, its
 * phase is carried to the sample after the last one fed, dilated with a
 * carrier, as a hit is carried to its hand-off; and a signal a later dwell
 * picks again (within the exclusions' one chip) replaces its waiting pick
 * with the fresher estimate, so the list holds each signal once.
 *
 * @param state         Must be non-NULL.
 * @param chip_phase    Out: each pick's code phase at the sample after
 *                      the last one fed, chips; at least @p max.
 * @param doppler_hz    Out: its Doppler estimate, Hz.
 * @param cn0_dbhz      Out: its C/N0 estimate, dB-Hz.
 * @param max           Capacity of each array.
 * @return The picks written, at most @p max; any past it are dropped.
 */
size_t dp_async_dsss_receiver_take_picks (
    dp_async_dsss_receiver_state_t *state, double *chip_phase,
    double *doppler_hz, double *cn0_dbhz, size_t max);

/**
 * @brief Whether the refine has decided: its carrier estimator is ready
 *        (and, with the fine hand-over on, the fine dwell is in), or it has
 *        given up at its block cap. The one predicate the receiver's own
 *        steps() and its period loop ask, exported for a test that stops a
 *        stream at that point (a checkpoint taken there) rather than keep a
 *        copy that drifts. No caller is promised it.
 *
 * @param state  Must be non-NULL, refining or not.
 * @return 1 when decided, else 0.
 */
int dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t *state);

/**
 * @brief Where the symbols of the last steps() call sit on the input, one for
 *        each symbol it demodulated, in order.
 *
 * A record's sample is the partial a symbol came out on, a quarter of a code
 * period wide, and later than the symbol by the filters' delay. This is the
 * strobe itself on the receiver's input, a fraction of a sample, with the
 * delays taken out: the demodulator's place for it, carried back through the
 * rate converter and through the code loop's own wraps.
 *
 * It runs with telemetry attached or without and changes no symbol. What it
 * counts is in the state blob, so a receiver a set_state() restored goes on
 * placing its symbols where the saved one would have.
 *
 * @param state  Must be non-NULL.
 * @param n      Receives how many.
 * @return Input samples from that call's first one, fractional and below 0
 *         for a symbol sent before it; NaN where it cannot be placed. Valid
 *         until the next call; may be NULL when @p n is 0.
 */
const double *dp__async_dsss_receiver_get_strobes (
    const dp_async_dsss_receiver_state_t *state, size_t *n);

/**
 * @brief The most events any one enable of a pooled receiver can have in
 *        @p x_len samples, however they are cut into calls.
 *
 * Nothing in the receiver runs faster than the partial sums its code loop
 * closes, or the samples the rate converter makes of them where those are
 * more. A hand-over adds what it reads again of the samples kept for it, and
 * the closes and the output of the fresh loop; a pool seeds a receiver only
 * between two groups, so there is one. Every call may add one event more, a
 * change of state.
 *
 * @param state  Must be non-NULL.
 * @param x_len  Samples.
 * @param calls  Calls they come in.
 * @return Events, or SIZE_MAX where that does not fit.
 */
size_t dp__async_dsss_receiver_events_max (
    const dp_async_dsss_receiver_state_t *state, size_t x_len, size_t calls);

#ifdef __cplusplus
}
#endif

#endif /* DP_ASYNC_DSSS_RECEIVER_PRIVATE_H */
