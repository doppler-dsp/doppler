/**
 * @file ratesync_private.h
 * @brief Where the terminal stage's next output reads the input.
 *
 * Not part of the public API. dp_ratesync_seed() places an output by this
 * mapping, and the harnesses that measure an output's timing error read it
 * back (native/tests/ratesync/ratesync_settle_test.h), so there is one
 * statement of it and a change to it moves both.
 *
 * The estimator seed's loop-level pieces live here too: the eye-to-seed
 * conversion and the acquisition's block, which every owner of the shared
 * loop (RateSync, MpskReceiver) runs by the same code. No caller outside
 * the library needs them; a `_private.h` is not exported, and an owner in
 * another module reaches it through the static archive, as async_dsss_pool
 * reaches async_dsss_receiver_private.h.
 */
#ifndef DP_RATESYNC_PRIVATE_H
#define DP_RATESYNC_PRIVATE_H

#include "doppler/ratesync/ratesync_core.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* The measured numbers of dp_ratesync_settle_rule(), each the worst
   over 4 to 10 dB and timing bandwidths of 0.0025 to 0.01 (doppler#4040).
   `validate_mpsk_receiver_dttl --settle N` prints them and its --check holds
   them. `bn` is the timing loop's bandwidth, the errors are in symbols. */
/** The strobe's error squared is this times bn, where it decides a slip. */
#define DP_RATESYNC_SETTLE_JITTER 0.29
/** Rate over bn times this is how much nearer the slip point a rate brings. */
#define DP_RATESYNC_SETTLE_SHIFT 0.32
/** Rate over bn times this is how far off the loop's rate already put it. */
#define DP_RATESYNC_SETTLE_OPEN 0.73
/** The rms scatter about that. */
#define DP_RATESYNC_SETTLE_SCATTER 0.036

/**
 * @brief The input instant, on the owner's input timeline, that the
 *        terminal stage's next output reads.
 *
 * The inputs the stage has been handed (`term_in`) and its accumulator's
 * lead (dp_resamp_get_ctrl_lead()) say where on the stage's own timeline;
 * `decim`, the owner's inputs to one terminal-stage input, scales that to
 * the owner's inputs; the cascade's group delay (`delay`, in those
 * inputs, dp_RateConverter_get_group_delay()) is what an output lags its
 * input by. Unsteered it is `outputs / rate - delay`; steered, the count
 * of outputs no longer says and the accumulator still does. Every owner
 * of the loop places a seed by this one statement (RateSync's
 * dp_ratesync_next_read() is it on RateSync's fields).
 *
 * @param l        A loop bound to its cascade (`term` non-NULL).
 * @param decim    The owner's inputs to one terminal-stage input.
 * @param term_in  Inputs the terminal stage has been handed.
 * @param delay    The cascade's group delay, in the owner's inputs.
 * @return The instant, in the owner's inputs since its create or reset.
 */
static inline double
dp_ratesync_loop_next_read (const dp_ratesync_loop_t *l, double decim,
                            uint64_t term_in, double delay)
{
  return decim * ((double)term_in + dp_resamp_get_ctrl_lead (l->term))
         - delay;
}

/**
 * @brief The outputs until the next one that can move the loop's control or
 *        make a symbol, that one included.
 *
 * Both happen on a strobe, every m-th output once the cascade has filled; a
 * seed ends on an output of its own.
 *
 * @param l  Must be non-NULL.
 * @return The count, 1 or more.
 */
static inline size_t
dp_ratesync_loop_outputs_to_strobe (const dp_ratesync_loop_t *l)
{
  if (l->seed_left)
    return 1u;
  const size_t at = (size_t)(l->out_count % l->m);
  return (size_t)l->prime_left + (at ? l->m - at : 0u) + 1u;
}

/**
 * @brief Seed the loop from an eye center on the owner's input timeline.
 *
 * The one conversion from an eye (an instant where a symbol is to be
 * read; any whole number of symbols either side will do, past or future)
 * to dp_ratesync_loop_seed()'s `ahead`: the distance from the next
 * output's read instant @p t_next (dp_ratesync_loop_next_read()) to the
 * next eye at or after it, wrapped into one symbol, in output periods at
 * the rate the loop will hold, `decim / (R (1 + integ))` inputs each.
 *
 * @param l         A loop bound to its cascade.
 * @param decim     The owner's inputs to one terminal-stage input.
 * @param t_next    dp_ratesync_loop_next_read() now.
 * @param eye       An eye center, in the owner's inputs.
 * @param rate      As dp_ratesync_loop_seed().
 * @param set_rate  As dp_ratesync_loop_seed().
 * @return DP_OK, or DP_ERR_INVALID with nothing changed: a non-finite
 *         @p eye, a loop with no cascade bound, a @p rate out of range.
 */
int dp_ratesync_loop_seed_eye (dp_ratesync_loop_t *l, double decim,
                               double t_next, double eye, double rate,
                               int set_rate);

/**
 * @brief One input to a feedforward acquisition's block, and the eye
 *        when a block passes.
 *
 * The block logic every owner of the loop runs while it acquires: the
 * first input of an acquisition (`*run` 0) resets the estimator and
 * marks its index as the block's origin, so the estimate's `eye` counts
 * from there; a block of @p symbols symbols (at the estimator's
 * DP_TIMING_EST_MATCHED_SPS) is closed, and one whose quality is at or above
 * @p quality returns its eye on the owner's timeline. A block that does
 * not pass is dropped and the next one starts on the next input.
 * Seeding from the eye (dp_ratesync_loop_seed_eye()) ends the
 * acquisition, and the owner clears `*run` then.
 *
 * @param est      A matched estimator (dp_timing_est_create_matched()).
 * @param symbols  Symbols a block estimates over, > 0.
 * @param quality  The pass figure, in (0, 1).
 * @param run      The owner's acquisition flag, kept in its state.
 * @param origin   The owner's block origin, kept in its state.
 * @param index    This input's index on the owner's timeline.
 * @param x        The input.
 * @param eye      Receives the eye when the return is 1.
 * @return 1 when this input closed a block that passed, else 0.
 */
int dp_ratesync_acquire_block (dp_timing_est_state_t *est, size_t symbols,
                               double quality, int *run, uint64_t *origin,
                               uint64_t index, float _Complex x,
                               double *eye);

/* The instant, on the input's timeline, that the terminal stage's next
   output reads. The inputs the stage has been handed and its accumulator's
   lead say where on its own timeline, the decimation ahead of it scales
   that to inputs, and the cascade's group delay is what an output lags the
   input by: dp_ratesync_loop_next_read() on RateSync's fields, the one
   statement every owner of the loop seeds by. The cascade must be bound
   (s->loop.term). */
static inline double
dp_ratesync_next_read (const dp_ratesync_state_t *s)
{
  return dp_ratesync_loop_next_read (&s->loop, s->decim, s->term_in,
                                     s->delay);
}

#ifdef __cplusplus
}
#endif

#endif /* DP_RATESYNC_PRIVATE_H */
